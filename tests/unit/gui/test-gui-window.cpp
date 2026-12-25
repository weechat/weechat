/*
 * SPDX-FileCopyrightText: 2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* Test window functions */

#include "CppUTest/TestHarness.h"

#include "tests-record.h"

extern "C"
{
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "src/core/core-config.h"
#include "src/core/core-config-file.h"
#include "src/core/core-hook.h"
#include "src/core/core-input.h"
#include "src/gui/gui-bar.h"
#include "src/gui/gui-bar-item.h"
#include "src/gui/gui-buffer.h"
#include "src/gui/gui-chat.h"
#include "src/gui/gui-history.h"
#include "src/gui/gui-hotlist.h"
#include "src/gui/gui-input.h"
#include "src/gui/gui-layout.h"
#include "src/gui/gui-line.h"
#include "src/gui/gui-window.h"
#include "src/plugins/plugin.h"

extern void gui_buffer_visited_remove_all ();
}

#define WEE_SCROLL(__function, __scroll)                                \
    snprintf (str_scroll, sizeof (str_scroll), "%s", __scroll);         \
    __function (gui_current_window, str_scroll);

/*
 * Return a timestamp built from a local date/time.
 */

time_t
test_gui_window_date (int year, int month, int day,
                      int hour, int min, int sec)
{
    struct tm date;

    memset (&date, 0, sizeof (date));
    date.tm_year = year - 1900;
    date.tm_mon = month - 1;
    date.tm_mday = day;
    date.tm_hour = hour;
    date.tm_min = min;
    date.tm_sec = sec;
    date.tm_isdst = -1;

    return mktime (&date);
}

/*
 * Return the index of a line in its buffer (-1 if line is NULL).
 */

int
test_gui_window_line_index (struct t_gui_line *line)
{
    int index;

    if (!line)
        return -1;

    index = 0;
    while (line->prev_line)
    {
        line = line->prev_line;
        index++;
    }
    return index;
}

/*
 * Return the line at an index in a buffer.
 */

struct t_gui_line *
test_gui_window_line_at (struct t_gui_buffer *buffer, int index)
{
    struct t_gui_line *ptr_line;

    ptr_line = buffer->lines->first_line;
    while (ptr_line && (index > 0))
    {
        ptr_line = ptr_line->next_line;
        index--;
    }
    return ptr_line;
}

/*
 * Reset scroll of current window (bottom of buffer).
 */

void
test_gui_window_scroll_reset (struct t_gui_line *start_line)
{
    gui_current_window->scroll->start_line = start_line;
    gui_current_window->scroll->start_line_pos = 0;
    gui_current_window->scroll->first_line_displayed = 0;
    gui_current_window->scroll->start_col = 0;
}

TEST_GROUP(GuiWindow)
{
};

/*
 * Test functions:
 *   gui_window_valid
 */

TEST(GuiWindow, Valid)
{
    int dummy;

    LONGS_EQUAL(0, gui_window_valid (NULL));
    LONGS_EQUAL(0, gui_window_valid ((struct t_gui_window *)0x1));

    LONGS_EQUAL(1, gui_window_valid (gui_windows));
    LONGS_EQUAL(1, gui_window_valid (gui_current_window));

    /* Stack address: it can never be a window (allocated on heap). */
    LONGS_EQUAL(0, gui_window_valid ((struct t_gui_window *)&dummy));
}

/*
 * Test functions:
 *   gui_window_get_integer
 */

TEST(GuiWindow, GetInteger)
{
    struct t_gui_window window;

    LONGS_EQUAL(0, gui_window_get_integer (NULL, NULL));
    LONGS_EQUAL(0, gui_window_get_integer (NULL, "number"));
    LONGS_EQUAL(0, gui_window_get_integer (gui_windows, NULL));
    LONGS_EQUAL(0, gui_window_get_integer (gui_windows, "invalid"));

    LONGS_EQUAL(1, gui_window_get_integer (gui_windows, "number"));

    /* Window not in list: it must not be used. */
    memset (&window, 0, sizeof (window));
    window.number = 42;
    LONGS_EQUAL(0, gui_window_get_integer (&window, "number"));
}

/*
 * Test functions:
 *   gui_window_get_string
 */

TEST(GuiWindow, GetString)
{
    STRCMP_EQUAL(NULL, gui_window_get_string (NULL, NULL));
    STRCMP_EQUAL(NULL, gui_window_get_string (NULL, "invalid"));
    STRCMP_EQUAL(NULL, gui_window_get_string (gui_windows, NULL));
    STRCMP_EQUAL(NULL, gui_window_get_string (gui_windows, "invalid"));
}

/*
 * Test functions:
 *   gui_window_get_pointer
 */

TEST(GuiWindow, GetPointer)
{
    struct t_gui_window window;

    POINTERS_EQUAL(NULL, gui_window_get_pointer (NULL, NULL));
    POINTERS_EQUAL(NULL, gui_window_get_pointer (NULL, "buffer"));
    POINTERS_EQUAL(NULL, gui_window_get_pointer (gui_windows, NULL));
    POINTERS_EQUAL(NULL, gui_window_get_pointer (gui_windows, "invalid"));

    POINTERS_EQUAL(gui_current_window,
                   gui_window_get_pointer (NULL, "current"));
    POINTERS_EQUAL(gui_windows->buffer,
                   gui_window_get_pointer (gui_windows, "buffer"));

    /* Window not in list: it must not be used. */
    memset (&window, 0, sizeof (window));
    window.buffer = gui_buffers;
    POINTERS_EQUAL(gui_current_window,
                   gui_window_get_pointer (&window, "current"));
    POINTERS_EQUAL(NULL, gui_window_get_pointer (&window, "buffer"));
}

/*
 * Test functions:
 *   gui_window_get_context_at_xy
 */

TEST(GuiWindow, GetContextAtXy)
{
    struct t_gui_window window;
    struct t_gui_window_scroll scroll;
    struct t_gui_window_coords coords[3];
    struct t_gui_line line;
    struct t_gui_line_data line_data;
    char message[] = "aaaaaaaaaaaaaaaaaaaaaaaaa test";
    char other_message[] = "bbbbbbbbbbbbbbbbbbbbbbbbb test";
    char *word, *focused_line, *focused_line_beginning, *focused_line_end;
    char *beginning, *end;
    int chat, line_x, i;
    struct t_gui_line *ptr_line;

    /*
     * Message displayed on 2 rows in a window with 20 columns, with the
     * long word wrapped in the middle and not aligned on second row
     * (option weechat.look.align_multiline_words = off):
     *
     *   row 0: "12:00 nick aaaaaaaaaa"  (message at x=10)
     *   row 1: "aaaaaaaaaaaaaaa test"   (message at x=0)
     */
    memset (&window, 0, sizeof (window));
    memset (&scroll, 0, sizeof (scroll));
    memset (&line, 0, sizeof (line));
    memset (&line_data, 0, sizeof (line_data));
    line_data.buffer = gui_buffers;
    line_data.message = message;
    line.data = &line_data;
    for (i = 0; i < 3; i++)
    {
        coords[i].line = NULL;
        coords[i].data = NULL;
        coords[i].data_x = -1;
        coords[i].time_x1 = -1;
        coords[i].time_x2 = -1;
        coords[i].buffer_x1 = -1;
        coords[i].buffer_x2 = -1;
        coords[i].prefix_x1 = -1;
        coords[i].prefix_x2 = -1;
    }
    coords[0].line = &line;
    coords[0].data = message;
    coords[0].data_x = 10;
    coords[1].line = &line;
    coords[1].data = message + 10;
    coords[1].data_x = 0;
    window.win_chat_width = 20;
    window.win_chat_height = 3;
    window.scroll = &scroll;
    window.coords = coords;
    window.coords_size = 3;

    /* not in a window */
    gui_window_get_context_at_xy (NULL, 0, 0,
                                  &chat, &ptr_line, &line_x, &word,
                                  &focused_line, &focused_line_beginning,
                                  &focused_line_end, &beginning, &end);
    LONGS_EQUAL(0, chat);
    POINTERS_EQUAL(NULL, ptr_line);

    /* outside chat area */
    gui_window_get_context_at_xy (&window, 20, 0,
                                  &chat, &ptr_line, &line_x, &word,
                                  &focused_line, &focused_line_beginning,
                                  &focused_line_end, &beginning, &end);
    LONGS_EQUAL(0, chat);
    POINTERS_EQUAL(NULL, ptr_line);

    /* empty row */
    gui_window_get_context_at_xy (&window, 0, 2,
                                  &chat, &ptr_line, &line_x, &word,
                                  &focused_line, &focused_line_beginning,
                                  &focused_line_end, &beginning, &end);
    LONGS_EQUAL(1, chat);
    POINTERS_EQUAL(NULL, ptr_line);
    LONGS_EQUAL(0, line_x);
    POINTERS_EQUAL(NULL, word);

    /* before message on first row */
    gui_window_get_context_at_xy (&window, 5, 0,
                                  &chat, &ptr_line, &line_x, &word,
                                  &focused_line, &focused_line_beginning,
                                  &focused_line_end, &beginning, &end);
    LONGS_EQUAL(1, chat);
    POINTERS_EQUAL(&line, ptr_line);
    LONGS_EQUAL(5, line_x);
    POINTERS_EQUAL(NULL, word);
    POINTERS_EQUAL(NULL, beginning);
    POINTERS_EQUAL(NULL, end);

    /* start of message on first row */
    gui_window_get_context_at_xy (&window, 10, 0,
                                  &chat, &ptr_line, &line_x, &word,
                                  &focused_line, &focused_line_beginning,
                                  &focused_line_end, &beginning, &end);
    LONGS_EQUAL(1, chat);
    POINTERS_EQUAL(&line, ptr_line);
    STRCMP_EQUAL("aaaaaaaaaaaaaaaaaaaaaaaaa", word);
    STRCMP_EQUAL("", beginning);
    STRCMP_EQUAL(message, end);
    STRCMP_EQUAL(message, focused_line);
    STRCMP_EQUAL("", focused_line_beginning);
    STRCMP_EQUAL(message, focused_line_end);
    free (word);
    free (focused_line);
    free (focused_line_beginning);
    free (focused_line_end);
    free (beginning);
    free (end);

    /* start of wrapped word on second row (not aligned) */
    gui_window_get_context_at_xy (&window, 0, 1,
                                  &chat, &ptr_line, &line_x, &word,
                                  &focused_line, &focused_line_beginning,
                                  &focused_line_end, &beginning, &end);
    LONGS_EQUAL(1, chat);
    POINTERS_EQUAL(&line, ptr_line);
    STRCMP_EQUAL("aaaaaaaaaaaaaaaaaaaaaaaaa", word);
    STRCMP_EQUAL("aaaaaaaaaa", beginning);
    STRCMP_EQUAL("aaaaaaaaaaaaaaa test", end);
    free (word);
    free (focused_line);
    free (focused_line_beginning);
    free (focused_line_end);
    free (beginning);
    free (end);

    /* word "test" on second row (not aligned) */
    gui_window_get_context_at_xy (&window, 16, 1,
                                  &chat, &ptr_line, &line_x, &word,
                                  &focused_line, &focused_line_beginning,
                                  &focused_line_end, &beginning, &end);
    LONGS_EQUAL(1, chat);
    POINTERS_EQUAL(&line, ptr_line);
    LONGS_EQUAL(16, line_x);
    STRCMP_EQUAL("test", word);
    STRCMP_EQUAL("aaaaaaaaaaaaaaaaaaaaaaaaa ", beginning);
    STRCMP_EQUAL("test", end);
    STRCMP_EQUAL(message, focused_line);
    STRCMP_EQUAL("aaaaaaaaaaaaaaaaaaaaaaaaa ", focused_line_beginning);
    STRCMP_EQUAL("test", focused_line_end);
    free (word);
    free (focused_line);
    free (focused_line_beginning);
    free (focused_line_end);
    free (beginning);
    free (end);

    /* last char of message on second row */
    gui_window_get_context_at_xy (&window, 19, 1,
                                  &chat, &ptr_line, &line_x, &word,
                                  &focused_line, &focused_line_beginning,
                                  &focused_line_end, &beginning, &end);
    LONGS_EQUAL(1, chat);
    POINTERS_EQUAL(&line, ptr_line);
    STRCMP_EQUAL("test", word);
    STRCMP_EQUAL("t", end);
    free (word);
    free (focused_line);
    free (focused_line_beginning);
    free (focused_line_end);
    free (beginning);
    free (end);

    /* data of second row outside message: no word, no text */
    coords[1].data = other_message;
    gui_window_get_context_at_xy (&window, 16, 1,
                                  &chat, &ptr_line, &line_x, &word,
                                  &focused_line, &focused_line_beginning,
                                  &focused_line_end, &beginning, &end);
    LONGS_EQUAL(1, chat);
    POINTERS_EQUAL(&line, ptr_line);
    POINTERS_EQUAL(NULL, word);
    POINTERS_EQUAL(NULL, focused_line);
    POINTERS_EQUAL(NULL, focused_line_beginning);
    POINTERS_EQUAL(NULL, focused_line_end);
    POINTERS_EQUAL(NULL, beginning);
    POINTERS_EQUAL(NULL, end);
}

/*
 * Test functions:
 *   gui_window_get_context_at_xy (lines displayed in chat area)
 */

#define WEE_GET_CONTEXT(__x, __y)                                       \
    gui_window_get_context_at_xy (gui_current_window,                   \
                                  gui_current_window->win_chat_x + __x, \
                                  gui_current_window->win_chat_y + __y, \
                                  &chat, &ptr_line, &line_x, &word,     \
                                  &focused_line,                        \
                                  &focused_line_beginning,              \
                                  &focused_line_end, &beginning, &end);

#define WEE_FREE_CONTEXT                                                \
    free (word);                                                        \
    free (focused_line);                                                \
    free (focused_line_beginning);                                      \
    free (focused_line_end);                                            \
    free (beginning);                                                   \
    free (end);

TEST(GuiWindow, GetContextAtXyChat)
{
    struct t_gui_buffer *old_buffer, *buffer, *buffer2, *buffer_free;
    struct t_gui_line *line1, *line2, *ptr_line;
    struct t_gui_window_coords *coords;
    char *word, *focused_line, *focused_line_beginning, *focused_line_end;
    char *beginning, *end, *ptr_data;
    int chat, line_x, data_x, coords_size;

    old_buffer = gui_current_window->buffer;
    config_file_option_set (config_look_day_change, "off", 1);
    config_file_option_set (config_look_read_marker, "none", 1);

    buffer = gui_buffer_new_user ("test_ctx", GUI_BUFFER_TYPE_FORMATTED);
    CHECK(buffer);
    gui_buffer_set (buffer, "input_multiline", "1");
    buffer2 = gui_buffer_new_user ("test_ctx2", GUI_BUFFER_TYPE_FORMATTED);
    CHECK(buffer2);
    gui_chat_printf_date_tags (buffer, 1700000000, NULL,
                               "nick\tfirst line\nsecond line");
    gui_chat_printf_date_tags (buffer2, 1700000001, NULL,
                               "alice\thello world");
    gui_buffer_merge (buffer2, buffer);
    gui_window_switch_to_buffer (gui_current_window, buffer, 1);
    gui_line_compute_buffer_max_length (buffer, buffer->mixed_lines);
    line1 = buffer->mixed_lines->first_line;
    line2 = buffer->mixed_lines->last_line;

    /*
     * Rows displayed:
     *   0: time, buffer "test_ctx", prefix "nick", message "first line"
     *   1: "second line" (aligned on message)
     *   2: time, buffer "test_ctx2", prefix "alice", message "hello world"
     */
    gui_chat_draw (buffer, 1);
    coords = gui_current_window->coords;
    POINTERS_EQUAL(line1, coords[0].line);
    POINTERS_EQUAL(line1, coords[1].line);
    POINTERS_EQUAL(line2, coords[2].line);
    data_x = coords[0].data_x;
    LONGS_EQUAL(data_x, coords[1].data_x);
    LONGS_EQUAL(data_x, coords[2].data_x);

    /* Time. */
    WEE_GET_CONTEXT(coords[0].time_x1, 0);
    LONGS_EQUAL(1, chat);
    POINTERS_EQUAL(line1, ptr_line);
    LONGS_EQUAL(coords[0].time_x1, line_x);
    CHECK(word);
    LONGS_EQUAL(8, strlen (word));
    LONGS_EQUAL(':', word[2]);
    POINTERS_EQUAL(NULL, focused_line);
    POINTERS_EQUAL(NULL, beginning);
    POINTERS_EQUAL(NULL, end);
    WEE_FREE_CONTEXT;

    /* Space after time: no word. */
    WEE_GET_CONTEXT(coords[0].time_x2 + 1, 0);
    LONGS_EQUAL(1, chat);
    POINTERS_EQUAL(line1, ptr_line);
    POINTERS_EQUAL(NULL, word);

    /* Buffer names. */
    WEE_GET_CONTEXT(coords[0].buffer_x1, 0);
    STRCMP_EQUAL("test_ctx", word);
    WEE_FREE_CONTEXT;
    WEE_GET_CONTEXT(coords[2].buffer_x2, 2);
    POINTERS_EQUAL(line2, ptr_line);
    STRCMP_EQUAL("test_ctx2", word);
    WEE_FREE_CONTEXT;

    /* Prefixes. */
    WEE_GET_CONTEXT(coords[0].prefix_x2, 0);
    STRCMP_EQUAL("nick", word);
    WEE_FREE_CONTEXT;
    WEE_GET_CONTEXT(coords[2].prefix_x1, 2);
    STRCMP_EQUAL("alice", word);
    WEE_FREE_CONTEXT;

    /* Word "line" in first line of message. */
    WEE_GET_CONTEXT(data_x + 7, 0);
    LONGS_EQUAL(data_x + 7, line_x);
    STRCMP_EQUAL("line", word);
    STRCMP_EQUAL("first line", focused_line);
    STRCMP_EQUAL("first l", focused_line_beginning);
    STRCMP_EQUAL("ine", focused_line_end);
    STRCMP_EQUAL("first l", beginning);
    STRCMP_EQUAL("ine\nsecond line", end);
    WEE_FREE_CONTEXT;

    /* Space between words: no word. */
    WEE_GET_CONTEXT(data_x + 5, 0);
    POINTERS_EQUAL(NULL, word);
    STRCMP_EQUAL("first line", focused_line);
    STRCMP_EQUAL("first", focused_line_beginning);
    STRCMP_EQUAL(" line", focused_line_end);
    WEE_FREE_CONTEXT;

    /* Word "line" in second line of message. */
    WEE_GET_CONTEXT(data_x + 8, 1);
    POINTERS_EQUAL(line1, ptr_line);
    STRCMP_EQUAL("line", word);
    STRCMP_EQUAL("second line", focused_line);
    STRCMP_EQUAL("second l", focused_line_beginning);
    STRCMP_EQUAL("ine", focused_line_end);
    STRCMP_EQUAL("first line\nsecond l", beginning);
    STRCMP_EQUAL("ine", end);
    WEE_FREE_CONTEXT;

    /* After end of message: no word, no text. */
    WEE_GET_CONTEXT(data_x + 15, 2);
    POINTERS_EQUAL(line2, ptr_line);
    POINTERS_EQUAL(NULL, word);
    POINTERS_EQUAL(NULL, focused_line);
    POINTERS_EQUAL(NULL, beginning);
    POINTERS_EQUAL(NULL, end);

    /* Row without data. */
    ptr_data = coords[2].data;
    coords[2].data = NULL;
    WEE_GET_CONTEXT(data_x, 2);
    LONGS_EQUAL(1, chat);
    POINTERS_EQUAL(line2, ptr_line);
    POINTERS_EQUAL(NULL, word);
    POINTERS_EQUAL(NULL, end);
    coords[2].data = ptr_data;

    /* Row after the end of coordinates. */
    coords_size = gui_current_window->coords_size;
    gui_current_window->coords_size = 2;
    WEE_GET_CONTEXT(data_x, 2);
    LONGS_EQUAL(1, chat);
    LONGS_EQUAL(data_x, line_x);
    POINTERS_EQUAL(NULL, ptr_line);
    gui_current_window->coords_size = coords_size;

    gui_buffer_unmerge (buffer2, -1);
    gui_buffer_close (buffer2);

    /* Buffer with free content and horizontal scroll. */
    buffer_free = gui_buffer_new_user ("test_ctx_free", GUI_BUFFER_TYPE_FREE);
    CHECK(buffer_free);
    gui_window_switch_to_buffer (gui_current_window, buffer_free, 1);
    gui_chat_printf_y (buffer_free, 0, "hello world");
    gui_chat_draw (buffer_free, 1);
    WEE_GET_CONTEXT(0, 0);
    LONGS_EQUAL(0, line_x);
    STRCMP_EQUAL("hello", word);
    STRCMP_EQUAL("hello world", end);
    WEE_FREE_CONTEXT;
    gui_current_window->scroll->start_col = 7;
    WEE_GET_CONTEXT(0, 0);
    LONGS_EQUAL(7, line_x);
    STRCMP_EQUAL("world", word);
    STRCMP_EQUAL("hello w", beginning);
    STRCMP_EQUAL("orld", end);
    WEE_FREE_CONTEXT;
    gui_current_window->scroll->start_col = 0;

    gui_window_switch_to_buffer (gui_current_window, old_buffer, 1);
    gui_buffer_close (buffer_free);
    gui_buffer_close (buffer);
    config_file_option_reset (config_look_day_change, 1);
    config_file_option_reset (config_look_read_marker, 1);
}

/*
 * Test functions:
 *   gui_window_zoom
 */

TEST(GuiWindow, Zoom)
{
    struct t_gui_buffer *buffer1, *buffer2;
    struct t_gui_window *ptr_other_window;

    gui_window_zoom (NULL);

    buffer1 = gui_buffer_new (NULL, "test1", NULL, NULL, NULL, NULL, NULL, NULL);
    CHECK(buffer1);
    buffer2 = gui_buffer_new (NULL, "test2", NULL, NULL, NULL, NULL, NULL, NULL);
    CHECK(buffer2);

    gui_buffer_visited_remove_all ();

    /* Two windows: test1 in top window (current), weechat in bottom window. */
    CHECK(gui_window_split_horizontal (gui_current_window, 50));
    gui_window_switch_to_buffer (gui_current_window, buffer1, 1);

    /* Zoom and switch to test2. */
    gui_window_zoom (gui_current_window);
    POINTERS_EQUAL(NULL, gui_windows->next_window);
    CHECK(gui_layout_search (GUI_LAYOUT_ZOOM));
    gui_window_switch_to_buffer (gui_current_window, buffer2, 1);
    LONGS_EQUAL(3, gui_buffers_visited_count);
    POINTERS_EQUAL(buffer2, last_gui_buffer_visited->buffer);
    POINTERS_EQUAL(buffer1, last_gui_buffer_visited->prev_buffer->buffer);

    /* Unzoom: test2 is kept in the zoomed window, visited buffers unchanged. */
    gui_window_zoom (gui_current_window);
    POINTERS_EQUAL(NULL, gui_layout_search (GUI_LAYOUT_ZOOM));
    CHECK(gui_windows->next_window);
    POINTERS_EQUAL(NULL, gui_windows->next_window->next_window);
    POINTERS_EQUAL(buffer2, gui_current_window->buffer);
    ptr_other_window = (gui_windows == gui_current_window) ?
        gui_windows->next_window : gui_windows;
    POINTERS_EQUAL(gui_buffers, ptr_other_window->buffer);
    LONGS_EQUAL(3, gui_buffers_visited_count);
    POINTERS_EQUAL(buffer2, last_gui_buffer_visited->buffer);
    POINTERS_EQUAL(buffer1, last_gui_buffer_visited->prev_buffer->buffer);

    gui_window_merge_all (gui_current_window);
    gui_window_switch_to_buffer (gui_current_window, gui_buffers, 1);
    gui_buffer_close (buffer1);
    gui_buffer_close (buffer2);
    gui_buffer_visited_remove_all ();
}

/*
 * Test functions:
 *   gui_window_layout_apply
 */

TEST(GuiWindow, LayoutApply)
{
    struct t_gui_layout *layout, *ptr_layout_zoom;

    gui_window_layout_apply (NULL);

    /* Layout with a single window. */
    layout = gui_layout_alloc ("test");
    CHECK(layout);
    gui_layout_add (layout);
    gui_layout_window_store (layout);

    /* No zoom. */
    CHECK(gui_window_split_horizontal (gui_current_window, 50));
    CHECK(gui_windows->next_window);
    gui_window_layout_apply (layout);
    POINTERS_EQUAL(NULL, gui_windows->next_window);
    POINTERS_EQUAL(NULL, gui_layout_search (GUI_LAYOUT_ZOOM));

    /* Zoom: the zoom is left, next zoom must zoom again. */
    CHECK(gui_window_split_horizontal (gui_current_window, 50));
    gui_window_zoom (gui_current_window);
    POINTERS_EQUAL(NULL, gui_windows->next_window);
    CHECK(gui_layout_search (GUI_LAYOUT_ZOOM));
    gui_window_layout_apply (layout);
    POINTERS_EQUAL(NULL, gui_windows->next_window);
    POINTERS_EQUAL(NULL, gui_layout_search (GUI_LAYOUT_ZOOM));
    CHECK(gui_window_split_horizontal (gui_current_window, 50));
    gui_window_zoom (gui_current_window);
    POINTERS_EQUAL(NULL, gui_windows->next_window);
    CHECK(gui_layout_search (GUI_LAYOUT_ZOOM));

    /* Apply the zoom layout: same as unzoom. */
    ptr_layout_zoom = gui_layout_search (GUI_LAYOUT_ZOOM);
    gui_window_layout_apply (ptr_layout_zoom);
    POINTERS_EQUAL(NULL, gui_layout_search (GUI_LAYOUT_ZOOM));
    CHECK(gui_windows->next_window);
    POINTERS_EQUAL(NULL, gui_windows->next_window->next_window);

    gui_window_merge_all (gui_current_window);
    gui_layout_remove (layout);
}

/* Actions done by the callback of bar item "test_action". */
int test_gui_window_count = 0;         /* number of calls before the action */
struct t_gui_window *test_gui_window_close = NULL;    /* window to close    */
struct t_gui_window *test_gui_window_keep = NULL;     /* close other window */
struct t_gui_buffer *test_gui_window_buffer_close = NULL; /* buffer closed  */

/*
 * Callback of bar item "test_action": when the counter reaches zero, close
 * a window and/or a buffer.
 */

char *
test_gui_window_item_action_cb (const void *pointer, void *data,
                                struct t_gui_bar_item *item,
                                struct t_gui_window *window,
                                struct t_gui_buffer *buffer,
                                struct t_hashtable *extra_info)
{
    struct t_gui_window *ptr_window;

    /* Make C++ compiler happy. */
    (void) pointer;
    (void) data;
    (void) item;
    (void) buffer;
    (void) extra_info;

    if ((test_gui_window_count <= 0)
        || (test_gui_window_keep && (window == test_gui_window_keep)))
    {
        return NULL;
    }

    test_gui_window_count--;
    if (test_gui_window_count > 0)
        return NULL;

    if (test_gui_window_buffer_close)
        gui_buffer_close (test_gui_window_buffer_close);
    ptr_window = (test_gui_window_close) ? test_gui_window_close : window;
    if (!test_gui_window_buffer_close)
        gui_window_close (ptr_window);

    return NULL;
}

/*
 * Set the action of bar item "test_action": close a buffer if "buffer" is not
 * NULL, otherwise close "window" (if NULL: window where the item is built,
 * ignoring window "keep").
 */

void
test_gui_window_set_action (int count, struct t_gui_window *window,
                            struct t_gui_window *keep,
                            struct t_gui_buffer *buffer)
{
    test_gui_window_count = count;
    test_gui_window_close = window;
    test_gui_window_keep = keep;
    test_gui_window_buffer_close = buffer;
}

TEST_GROUP(GuiWindowAction)
{
    struct t_gui_bar_item *item;
    struct t_gui_bar *bar, *bar_active;
    struct t_gui_buffer *buffer1, *buffer2;

    void setup ()
    {
        test_gui_window_set_action (0, NULL, NULL, NULL);
        item = gui_bar_item_new (NULL, "test_action",
                                 &test_gui_window_item_action_cb, NULL, NULL);
        bar = gui_bar_new ("test_action", "off", "0", "window", "", "top",
                           "horizontal", "horizontal", "1", "0",
                           "default", "default", "default", "default",
                           "off", "test_action");
        bar_active = NULL;
        buffer1 = gui_buffer_new_user ("test1", GUI_BUFFER_TYPE_DEFAULT);
        buffer2 = gui_buffer_new_user ("test2", GUI_BUFFER_TYPE_DEFAULT);
    }

    void teardown ()
    {
        test_gui_window_set_action (0, NULL, NULL, NULL);
        gui_window_merge_all (gui_current_window);
        gui_window_switch_to_buffer (gui_current_window, gui_buffers, 1);
        gui_buffer_close (buffer1);
        gui_buffer_close (buffer2);
        gui_bar_free (bar_active);
        gui_bar_free (bar);
        gui_bar_item_free (item);
    }

    /* Add a bar displayed only in the current window. */
    void add_bar_active ()
    {
        bar_active = gui_bar_new ("test_active", "off", "0", "window",
                                  "active", "top",
                                  "horizontal", "horizontal", "1", "0",
                                  "default", "default", "default", "default",
                                  "off", "test");
    }
};

/*
 * Test functions:
 *   gui_window_swap (window or buffer closed by a callback)
 */

TEST(GuiWindowAction, Swap)
{
    struct t_gui_window *window1, *window2;
    int i;

    for (i = 0; i < 2; i++)
    {
        window1 = gui_current_window;
        window2 = gui_window_split_horizontal (window1, 50);
        CHECK(window2);
        gui_window_switch_to_buffer (window1, buffer1, 1);
        gui_window_switch_to_buffer (window2, gui_buffers, 1);

        /* Close the other window or the buffer to display in this window. */
        test_gui_window_set_action (1, (i == 0) ? window2 : NULL, NULL,
                                    (i == 0) ? NULL : buffer1);
        gui_window_swap (window1, 0);
        LONGS_EQUAL(0, test_gui_window_count);
        LONGS_EQUAL((i == 0) ? 0 : 1, gui_window_valid (window2));
        LONGS_EQUAL((i == 0) ? 1 : 0, gui_buffer_valid (buffer1));
        POINTERS_EQUAL(gui_buffers, window1->buffer);

        gui_window_merge_all (gui_current_window);
    }
}

/*
 * Test functions:
 *   gui_window_switch (window closed by a callback)
 */

TEST(GuiWindowAction, Switch)
{
    struct t_gui_window *window1, *window2;
    int i, close_old;

    for (i = 0; i < 2; i++)
    {
        /* Bars are changed in the old window. */
        if (i == 1)
            add_bar_active ();
        for (close_old = 0; close_old < 2; close_old++)
        {
            window1 = gui_current_window;
            window2 = gui_window_split_horizontal (window1, 50);
            CHECK(window2);
            POINTERS_EQUAL(window2, gui_current_window);

            test_gui_window_set_action (1, (close_old) ? window2 : window1,
                                        NULL, NULL);
            gui_window_switch (window1);
            LONGS_EQUAL(0, test_gui_window_count);
            LONGS_EQUAL((close_old) ? 1 : 0, gui_window_valid (window1));
            LONGS_EQUAL((close_old) ? 0 : 1, gui_window_valid (window2));
            POINTERS_EQUAL((close_old) ? window1 : window2, gui_current_window);
            POINTERS_EQUAL(NULL, gui_windows->next_window);
        }
    }
}

/*
 * Test functions:
 *   gui_window_split_horizontal (new window closed by a callback)
 *   gui_window_split_vertical (new window closed by a callback)
 */

TEST(GuiWindowAction, Split)
{
    test_gui_window_set_action (1, NULL, gui_current_window, NULL);
    POINTERS_EQUAL(NULL, gui_window_split_horizontal (gui_current_window, 50));
    LONGS_EQUAL(0, test_gui_window_count);
    POINTERS_EQUAL(NULL, gui_windows->next_window);

    test_gui_window_set_action (1, NULL, gui_current_window, NULL);
    POINTERS_EQUAL(NULL, gui_window_split_vertical (gui_current_window, 50));
    LONGS_EQUAL(0, test_gui_window_count);
    POINTERS_EQUAL(NULL, gui_windows->next_window);
}

/*
 * Test functions:
 *   gui_buffer_zoom (merged buffer closed by a callback)
 */

TEST(GuiWindowAction, BufferZoom)
{
    struct t_gui_buffer *buffer, *buffer_closed;
    int i;

    /* Close the buffer to zoom, then the other merged buffer. */
    for (i = 0; i < 2; i++)
    {
        buffer = gui_buffer_new_user ("test3", GUI_BUFFER_TYPE_DEFAULT);
        CHECK(buffer);
        buffer_closed = gui_buffer_new_user ("test4", GUI_BUFFER_TYPE_DEFAULT);
        CHECK(buffer_closed);
        gui_buffer_merge (buffer_closed, buffer);
        gui_window_switch_to_buffer (gui_current_window,
                                     (i == 0) ? buffer_closed : buffer, 1);
        gui_buffer_set_active_buffer ((i == 0) ? buffer : buffer_closed);

        test_gui_window_set_action (1, NULL, NULL, buffer_closed);
        gui_buffer_zoom ((i == 0) ? buffer_closed : buffer);
        LONGS_EQUAL(0, test_gui_window_count);
        LONGS_EQUAL(0, gui_buffer_valid (buffer_closed));
        LONGS_EQUAL(1, gui_buffer_valid (buffer));
        LONGS_EQUAL(0, buffer->zoomed);
        LONGS_EQUAL(1, buffer->active);
        POINTERS_EQUAL(buffer->own_lines, buffer->lines);
        gui_buffer_close (buffer);
    }
}

/*
 * Signal callback: do the action set by function test_gui_window_set_action.
 */

int
test_gui_window_signal_action_cb (const void *pointer, void *data,
                                  const char *signal, const char *type_data,
                                  void *signal_data)
{
    /* Make C++ compiler happy. */
    (void) pointer;
    (void) data;
    (void) signal;
    (void) type_data;
    (void) signal_data;

    test_gui_window_item_action_cb (NULL, NULL, NULL, NULL, NULL, NULL);

    return WEECHAT_RC_OK;
}

/*
 * Check that the tree and the list of windows are consistent.
 */

void
test_gui_window_check_tree ()
{
    struct t_gui_buffer *ptr_buffer;
    struct t_gui_window *ptr_window;
    struct t_gui_window_tree *ptr_tree;
    int count;

    LONGS_EQUAL(1, gui_window_valid (gui_current_window));
    for (ptr_window = gui_windows; ptr_window;
         ptr_window = ptr_window->next_window)
    {
        CHECK(ptr_window->ptr_tree);
        POINTERS_EQUAL(ptr_window, ptr_window->ptr_tree->window);
        ptr_tree = ptr_window->ptr_tree;
        while (ptr_tree->parent_node)
        {
            ptr_tree = ptr_tree->parent_node;
        }
        POINTERS_EQUAL(gui_windows_tree, ptr_tree);
        LONGS_EQUAL(1, gui_buffer_valid (ptr_window->buffer));
    }

    /* Check number of windows displaying each buffer. */
    for (ptr_buffer = gui_buffers; ptr_buffer;
         ptr_buffer = ptr_buffer->next_buffer)
    {
        count = 0;
        for (ptr_window = gui_windows; ptr_window;
             ptr_window = ptr_window->next_window)
        {
            if (ptr_window->buffer == ptr_buffer)
                count++;
        }
        LONGS_EQUAL(count, ptr_buffer->num_displayed);
    }
}

int test_gui_window_command_count = 0;

/*
 * Signal callback: execute a command ("pointer") once on the window received
 * in signal data if it is still in the list of windows, otherwise on the
 * current window.
 */

int
test_gui_window_signal_command_cb (const void *pointer, void *data,
                                   const char *signal, const char *type_data,
                                   void *signal_data)
{
    struct t_gui_window *ptr_window;
    char command[256];

    /* Make C++ compiler happy. */
    (void) data;
    (void) signal;
    (void) type_data;

    if (test_gui_window_command_count++ > 0)
        return WEECHAT_RC_OK;

    ptr_window = (struct t_gui_window *)signal_data;
    if (!gui_window_valid (ptr_window))
        ptr_window = gui_current_window;
    snprintf (command, sizeof (command),
              (const char *)pointer, ptr_window->number);
    input_data (gui_buffers, command, NULL, 0, 0);

    return WEECHAT_RC_OK;
}

/*
 * Test functions:
 *   gui_window_new (action in callback)
 *   gui_window_free (action in callback)
 *   gui_window_split_horizontal (action in callback)
 *   gui_window_split_vertical (action in callback)
 *   gui_window_merge (action in callback)
 *   gui_window_merge_all (action in callback)
 *   gui_window_close (action in callback)
 *   gui_window_swap (action in callback)
 *
 * A callback of a signal sent when a window is opened or closed closes, splits,
 * merges, swaps or resizes a window.
 */

TEST(GuiWindowAction, SignalsWindow)
{
    const char *signals[] = {
        "window_opened", "window_closing", "window_closed", "window_switch",
        NULL,
    };
    const char *commands[] = {
        "/window close -window %d",
        "/window merge -window %d",
        "/window merge -window %d all",
        "/window merge -window 1 all",
        "/eval -s /window splitv -window 2;/window close -window 2",
        "/window splith -window %d",
        "/window splitv -window %d",
        "/window swap -window %d",
        "/window resize -window %d +5",
        "/layout store test_action",
        NULL,
    };
    struct t_hook *hook;
    int i, j, action;

    record_start ();

    for (i = 0; signals[i]; i++)
    {
        for (j = 0; commands[j]; j++)
        {
            for (action = 0; action < 5; action++)
            {
                /* Three windows. */
                CHECK(gui_window_split_horizontal (gui_current_window, 50));
                CHECK(gui_window_split_vertical (gui_current_window, 50));

                test_gui_window_command_count = 0;
                hook = hook_signal (NULL, signals[i],
                                    &test_gui_window_signal_command_cb,
                                    commands[j], NULL);
                CHECK(hook);
                switch (action)
                {
                    case 0:
                        gui_window_close (gui_current_window);
                        break;
                    case 1:
                        gui_window_merge (gui_current_window);
                        break;
                    case 2:
                        gui_window_merge_all (gui_current_window);
                        break;
                    case 3:
                        gui_window_split_horizontal (gui_current_window, 50);
                        break;
                    case 4:
                        gui_window_split_vertical (gui_current_window, 50);
                        break;
                }
                unhook (hook);
                test_gui_window_check_tree ();

                gui_window_merge_all (gui_current_window);
                POINTERS_EQUAL(NULL, gui_windows->next_window);
                test_gui_window_check_tree ();
            }
        }
    }

    record_stop ();

    gui_layout_remove (gui_layout_search ("test_action"));
}

/*
 * Test functions:
 *   gui_window_split_horizontal (new window closed by a callback)
 *   gui_window_split_vertical (new window closed by a callback)
 *
 * The size of the window is unchanged if the new window is closed by a callback
 * of signal "window_opened".
 */

TEST(GuiWindowAction, SplitClosedOnOpen)
{
    struct t_gui_window *window;
    struct t_hook *hook;
    int i, y, width, height;

    window = gui_current_window;
    y = window->win_y;
    width = window->win_width;
    height = window->win_height;

    for (i = 0; i < 2; i++)
    {
        test_gui_window_command_count = 0;
        hook = hook_signal (NULL, "window_opened",
                            &test_gui_window_signal_command_cb,
                            "/window close -window %d", NULL);
        CHECK(hook);
        POINTERS_EQUAL(NULL,
                       (i == 0) ?
                       gui_window_split_horizontal (window, 50) :
                       gui_window_split_vertical (window, 50));
        unhook (hook);
        POINTERS_EQUAL(window, gui_windows);
        POINTERS_EQUAL(NULL, gui_windows->next_window);
        LONGS_EQUAL(y, window->win_y);
        LONGS_EQUAL(width, window->win_width);
        LONGS_EQUAL(height, window->win_height);
        LONGS_EQUAL(100, window->win_width_pct);
        LONGS_EQUAL(100, window->win_height_pct);
        test_gui_window_check_tree ();
    }
}

/*
 * Test functions:
 *   gui_window_switch_to_buffer (window or buffer closed by a callback of
 *                                signal "hotlist_changed")
 */

TEST(GuiWindowAction, HotlistChanged)
{
    struct t_gui_window *window;
    struct t_gui_bar *ptr_bar;
    struct t_hook *hook;
    int i, bars_hidden[32], num_bars;

    for (i = 0; i < 2; i++)
    {
        window = gui_window_split_horizontal (gui_current_window, 50);
        CHECK(window);

        /* No window bar: they are not built after the signal. */
        num_bars = 0;
        for (ptr_bar = gui_bars; ptr_bar; ptr_bar = ptr_bar->next_bar)
        {
            CHECK(num_bars < 32);
            bars_hidden[num_bars++] = CONFIG_BOOLEAN(
                ptr_bar->options[GUI_BAR_OPTION_HIDDEN]);
            config_file_option_set (ptr_bar->options[GUI_BAR_OPTION_HIDDEN],
                                    "on", 1);
        }

        CHECK(gui_hotlist_add (buffer1, GUI_HOTLIST_MESSAGE, NULL, 0));
        hook = hook_signal (NULL, "hotlist_changed",
                            &test_gui_window_signal_action_cb, NULL, NULL);
        CHECK(hook);
        test_gui_window_set_action (1, (i == 0) ? window : NULL, NULL,
                                    (i == 0) ? NULL : buffer1);
        gui_window_switch_to_buffer (window, buffer1, 1);
        unhook (hook);

        LONGS_EQUAL(0, test_gui_window_count);
        LONGS_EQUAL((i == 0) ? 0 : 1, gui_window_valid (window));
        LONGS_EQUAL((i == 0) ? 1 : 0, gui_buffer_valid (buffer1));

        num_bars = 0;
        for (ptr_bar = gui_bars; ptr_bar; ptr_bar = ptr_bar->next_bar)
        {
            config_file_option_set (ptr_bar->options[GUI_BAR_OPTION_HIDDEN],
                                    (bars_hidden[num_bars++]) ? "on" : "off",
                                    1);
        }
        gui_window_merge_all (gui_current_window);
    }
}

/*
 * Test functions:
 *   gui_buffer_jump_smart (window closed by a callback)
 */

TEST(GuiWindowAction, BufferJumpSmart)
{
    struct t_gui_window *window;
    int i;

    gui_hotlist_clear (GUI_HOTLIST_MASK_MAX);

    for (i = 0; i < 2; i++)
    {
        window = gui_window_split_horizontal (gui_current_window, 50);
        CHECK(window);
        gui_hotlist_initial_buffer = NULL;
        /* Jump to buffer in hotlist, then back to initial buffer. */
        if (i == 0)
            CHECK(gui_hotlist_add (buffer1, GUI_HOTLIST_MESSAGE, NULL, 0));
        else
            gui_hotlist_initial_buffer = buffer2;

        test_gui_window_set_action (1, window, NULL, NULL);
        gui_buffer_jump_smart (window);
        LONGS_EQUAL(0, test_gui_window_count);
        LONGS_EQUAL(0, gui_window_valid (window));

        gui_hotlist_clear (GUI_HOTLIST_MASK_MAX);
        gui_hotlist_initial_buffer = NULL;
    }
}

/*
 * Test functions:
 *   gui_layout_window_apply (window closed by a callback)
 *   gui_layout_window_apply_tree (window closed by a callback)
 *   gui_layout_window_assign_all_buffers (window closed by a callback)
 *   gui_layout_window_assign_buffer (window closed by a callback)
 */

TEST(GuiWindowAction, Layout)
{
    struct t_gui_layout *layout;
    struct t_gui_window *window;
    int i, done;

    /* Layout with 3 windows. */
    window = gui_window_split_horizontal (gui_current_window, 50);
    CHECK(window);
    gui_window_switch_to_buffer (window, buffer1, 1);
    window = gui_window_split_vertical (window, 50);
    CHECK(window);
    gui_window_switch_to_buffer (window, buffer2, 1);
    layout = gui_layout_alloc ("test_action");
    CHECK(layout);
    gui_layout_window_store (layout);

    /* Close the window at the first build of bar item, then second, etc. */
    done = 0;
    for (i = 1; i < 50; i++)
    {
        test_gui_window_set_action (i, NULL, NULL, NULL);
        gui_layout_window_apply (layout, -1);
        done = (test_gui_window_count > 0);
        test_gui_window_set_action (0, NULL, NULL, NULL);
        LONGS_EQUAL(1, gui_window_valid (gui_current_window));
        if (done)
            break;
    }
    LONGS_EQUAL(1, done);
    CHECK(i > 5);

    /* Close the window when a buffer is assigned to windows. */
    gui_window_merge_all (gui_current_window);
    gui_window_switch_to_buffer (gui_current_window, gui_buffers, 1);
    CHECK(gui_window_split_horizontal (gui_current_window, 50));
    for (window = gui_windows; window; window = window->next_window)
    {
        gui_window_set_layout_plugin_name (window, "core");
        gui_window_set_layout_buffer_name (window, "test1");
    }
    test_gui_window_set_action (1, NULL, NULL, NULL);
    gui_layout_window_assign_buffer (buffer1);
    LONGS_EQUAL(0, test_gui_window_count);
    POINTERS_EQUAL(NULL, gui_windows->next_window);

    gui_layout_window_reset ();
    gui_layout_free (layout);
}

TEST_GROUP(GuiWindowScroll)
{
    struct t_gui_buffer *buffer = NULL;
    struct t_gui_buffer *old_buffer = NULL;
    struct t_gui_line *lines[7];

    void setup ()
    {
        struct t_gui_line *ptr_line;
        int i;

        buffer = gui_buffer_new_user ("test_window_scroll",
                                      GUI_BUFFER_TYPE_FORMATTED);
        old_buffer = gui_current_window->buffer;
        gui_window_switch_to_buffer (gui_current_window, buffer, 1);

        gui_chat_printf_date_tags (
            buffer, test_gui_window_date (2025, 12, 31, 10, 0, 0), NULL,
            "nick1\tmessage 1");
        gui_chat_printf_date_tags (
            buffer, test_gui_window_date (2026, 1, 1, 8, 0, 0), NULL,
            "nick2\tmessage 2");
        gui_chat_printf_date_tags (
            buffer, test_gui_window_date (2026, 1, 1, 10, 0, 0), NULL,
            "nick1\tmessage 3");
        gui_chat_printf_date_tags (
            buffer, test_gui_window_date (2026, 1, 1, 10, 30, 0), NULL,
            "nick2\tmessage 4");
        gui_chat_printf_date_tags (
            buffer, test_gui_window_date (2026, 1, 1, 10, 30, 30), NULL,
            "nick1\tmessage 5");
        gui_chat_printf_date_tags (
            buffer, test_gui_window_date (2026, 1, 1, 10, 30, 40), NULL,
            "nick2\tmessage 6");
        gui_chat_printf_date_tags (
            buffer, test_gui_window_date (2026, 1, 1, 10, 31, 40), NULL,
            "nick1\tmessage 7");

        i = 0;
        for (ptr_line = buffer->lines->first_line; ptr_line;
             ptr_line = ptr_line->next_line)
        {
            lines[i++] = ptr_line;
        }
        test_gui_window_scroll_reset (NULL);
    }

    void teardown ()
    {
        test_gui_window_scroll_reset (NULL);
        gui_window_switch_to_buffer (gui_current_window, old_buffer, 1);
        gui_buffer_close (buffer);
        buffer = NULL;
    }
};

/*
 * Test functions:
 *   gui_window_scroll (number of messages)
 */

TEST(GuiWindowScroll, ScrollMessages)
{
    char str_scroll[64];

    /* Invalid scroll: no change. */
    WEE_SCROLL(gui_window_scroll, "");
    POINTERS_EQUAL(NULL, gui_current_window->scroll->start_line);
    WEE_SCROLL(gui_window_scroll, "0");
    POINTERS_EQUAL(NULL, gui_current_window->scroll->start_line);
    WEE_SCROLL(gui_window_scroll, "-");
    POINTERS_EQUAL(NULL, gui_current_window->scroll->start_line);
    WEE_SCROLL(gui_window_scroll, "-x");
    POINTERS_EQUAL(NULL, gui_current_window->scroll->start_line);
    WEE_SCROLL(gui_window_scroll, "-2x");
    POINTERS_EQUAL(NULL, gui_current_window->scroll->start_line);
    test_gui_window_scroll_reset (lines[3]);
    WEE_SCROLL(gui_window_scroll, "+x");
    POINTERS_EQUAL(lines[3], gui_current_window->scroll->start_line);
    test_gui_window_scroll_reset (NULL);

    /* Scroll up from bottom. */
    WEE_SCROLL(gui_window_scroll, "-1");
    POINTERS_EQUAL(lines[5], gui_current_window->scroll->start_line);
    LONGS_EQUAL(0, gui_current_window->scroll->first_line_displayed);
    WEE_SCROLL(gui_window_scroll, "-2");
    POINTERS_EQUAL(lines[3], gui_current_window->scroll->start_line);
    test_gui_window_scroll_reset (NULL);
    WEE_SCROLL(gui_window_scroll, "-6");
    POINTERS_EQUAL(lines[0], gui_current_window->scroll->start_line);
    LONGS_EQUAL(1, gui_current_window->scroll->first_line_displayed);

    /* Scroll up beyond first line: scroll to top. */
    test_gui_window_scroll_reset (NULL);
    WEE_SCROLL(gui_window_scroll, "-100");
    POINTERS_EQUAL(lines[0], gui_current_window->scroll->start_line);

    /* Scroll down. */
    WEE_SCROLL(gui_window_scroll, "+2");
    POINTERS_EQUAL(lines[2], gui_current_window->scroll->start_line);
    WEE_SCROLL(gui_window_scroll, "3");
    POINTERS_EQUAL(lines[5], gui_current_window->scroll->start_line);

    /* Scroll down beyond last line: scroll to bottom. */
    WEE_SCROLL(gui_window_scroll, "+100");
    POINTERS_EQUAL(NULL, gui_current_window->scroll->start_line);

    /* Filtered lines are skipped. */
    test_gui_window_scroll_reset (NULL);
    lines[5]->data->displayed = 0;
    WEE_SCROLL(gui_window_scroll, "-1");
    POINTERS_EQUAL(lines[4], gui_current_window->scroll->start_line);
    lines[5]->data->displayed = 1;
}

/*
 * Test functions:
 *   gui_window_scroll (time)
 */

TEST(GuiWindowScroll, ScrollTime)
{
    char str_scroll[64];

    /* Seconds. */
    WEE_SCROLL(gui_window_scroll, "-30s");
    POINTERS_EQUAL(lines[5], gui_current_window->scroll->start_line);
    test_gui_window_scroll_reset (NULL);
    WEE_SCROLL(gui_window_scroll, "-90s");
    POINTERS_EQUAL(lines[3], gui_current_window->scroll->start_line);
    test_gui_window_scroll_reset (lines[5]);
    WEE_SCROLL(gui_window_scroll, "-s");
    POINTERS_EQUAL(lines[4], gui_current_window->scroll->start_line);
    test_gui_window_scroll_reset (NULL);
    WEE_SCROLL(gui_window_scroll, "-s");
    POINTERS_EQUAL(lines[5], gui_current_window->scroll->start_line);

    /* Minutes. */
    test_gui_window_scroll_reset (NULL);
    WEE_SCROLL(gui_window_scroll, "-1m");
    POINTERS_EQUAL(lines[5], gui_current_window->scroll->start_line);
    test_gui_window_scroll_reset (NULL);
    WEE_SCROLL(gui_window_scroll, "-2m");
    POINTERS_EQUAL(lines[2], gui_current_window->scroll->start_line);
    test_gui_window_scroll_reset (lines[3]);
    WEE_SCROLL(gui_window_scroll, "+m");
    POINTERS_EQUAL(lines[6], gui_current_window->scroll->start_line);

    /* Hours. */
    test_gui_window_scroll_reset (NULL);
    WEE_SCROLL(gui_window_scroll, "-1h");
    POINTERS_EQUAL(lines[1], gui_current_window->scroll->start_line);
    test_gui_window_scroll_reset (lines[3]);
    WEE_SCROLL(gui_window_scroll, "-30m");
    POINTERS_EQUAL(lines[2], gui_current_window->scroll->start_line);
    test_gui_window_scroll_reset (NULL);
    WEE_SCROLL(gui_window_scroll, "-h");
    POINTERS_EQUAL(lines[1], gui_current_window->scroll->start_line);

    /* Days. */
    test_gui_window_scroll_reset (NULL);
    WEE_SCROLL(gui_window_scroll, "-1d");
    POINTERS_EQUAL(lines[0], gui_current_window->scroll->start_line);
    test_gui_window_scroll_reset (NULL);
    WEE_SCROLL(gui_window_scroll, "-d");
    POINTERS_EQUAL(lines[0], gui_current_window->scroll->start_line);
    test_gui_window_scroll_reset (lines[0]);
    WEE_SCROLL(gui_window_scroll, "+d");
    POINTERS_EQUAL(lines[1], gui_current_window->scroll->start_line);

    /* Months. */
    test_gui_window_scroll_reset (lines[0]);
    WEE_SCROLL(gui_window_scroll, "+M");
    POINTERS_EQUAL(lines[1], gui_current_window->scroll->start_line);
    test_gui_window_scroll_reset (lines[0]);
    WEE_SCROLL(gui_window_scroll, "+1M");
    POINTERS_EQUAL(NULL, gui_current_window->scroll->start_line);

    /* Years. */
    test_gui_window_scroll_reset (NULL);
    WEE_SCROLL(gui_window_scroll, "-y");
    POINTERS_EQUAL(lines[0], gui_current_window->scroll->start_line);
    test_gui_window_scroll_reset (lines[0]);
    WEE_SCROLL(gui_window_scroll, "+1y");
    POINTERS_EQUAL(NULL, gui_current_window->scroll->start_line);
}

/*
 * Test functions:
 *   gui_window_scroll (buffer with free content)
 */

TEST(GuiWindowScroll, ScrollFree)
{
    struct t_gui_buffer *buffer_free;
    char str_scroll[64];
    int i;

    buffer_free = gui_buffer_new_user ("test_window_scroll_free",
                                       GUI_BUFFER_TYPE_FREE);
    CHECK(buffer_free);
    gui_window_switch_to_buffer (gui_current_window, buffer_free, 1);
    for (i = 0; i < 10; i++)
    {
        gui_chat_printf_y (buffer_free, i, "line %d", i);
    }
    test_gui_window_scroll_reset (NULL);

    /* Scroll up not possible from the first line. */
    WEE_SCROLL(gui_window_scroll, "-2");
    POINTERS_EQUAL(NULL, gui_current_window->scroll->start_line);

    /* Scroll down. */
    WEE_SCROLL(gui_window_scroll, "+3");
    POINTERS_EQUAL(buffer_free->lines->first_line->next_line->next_line->next_line,
                   gui_current_window->scroll->start_line);
    WEE_SCROLL(gui_window_scroll, "-1");
    POINTERS_EQUAL(buffer_free->lines->first_line->next_line->next_line,
                   gui_current_window->scroll->start_line);

    /* Scroll up from the end of buffer. */
    test_gui_window_scroll_reset (NULL);
    WEE_SCROLL(gui_window_scroll, "--2");
    POINTERS_EQUAL(buffer_free->lines->last_line->prev_line->prev_line,
                   gui_current_window->scroll->start_line);

    /* Scroll down beyond last line: no scroll to bottom. */
    WEE_SCROLL(gui_window_scroll, "+100");
    POINTERS_EQUAL(buffer_free->lines->last_line->prev_line->prev_line,
                   gui_current_window->scroll->start_line);

    test_gui_window_scroll_reset (NULL);
    gui_window_switch_to_buffer (gui_current_window, buffer, 1);
    gui_buffer_close (buffer_free);
}

/*
 * Test functions:
 *   gui_window_scroll_horiz
 */

TEST(GuiWindowScroll, ScrollHoriz)
{
    char str_scroll[64];

    /* Invalid scroll: no change. */
    WEE_SCROLL(gui_window_scroll_horiz, "");
    LONGS_EQUAL(0, gui_current_window->scroll->start_col);
    WEE_SCROLL(gui_window_scroll_horiz, "0");
    LONGS_EQUAL(0, gui_current_window->scroll->start_col);
    WEE_SCROLL(gui_window_scroll_horiz, "+abc");
    LONGS_EQUAL(0, gui_current_window->scroll->start_col);

    WEE_SCROLL(gui_window_scroll_horiz, "+10");
    LONGS_EQUAL(10, gui_current_window->scroll->start_col);
    WEE_SCROLL(gui_window_scroll_horiz, "5");
    LONGS_EQUAL(15, gui_current_window->scroll->start_col);
    WEE_SCROLL(gui_window_scroll_horiz, "-3");
    LONGS_EQUAL(12, gui_current_window->scroll->start_col);
    WEE_SCROLL(gui_window_scroll_horiz, "-100");
    LONGS_EQUAL(0, gui_current_window->scroll->start_col);

    /* Percentage of chat width. */
    WEE_SCROLL(gui_window_scroll_horiz, "+50%");
    LONGS_EQUAL(gui_current_window->win_chat_width / 2,
                gui_current_window->scroll->start_col);
    WEE_SCROLL(gui_window_scroll_horiz, "-50%");
    LONGS_EQUAL(0, gui_current_window->scroll->start_col);
}

/*
 * Test functions:
 *   gui_window_scroll_previous_highlight
 *   gui_window_scroll_next_highlight
 */

TEST(GuiWindowScroll, ScrollHighlight)
{
    gui_window_scroll_previous_highlight (NULL);
    gui_window_scroll_next_highlight (NULL);

    /* No highlight: scroll to bottom. */
    test_gui_window_scroll_reset (lines[2]);
    gui_window_scroll_previous_highlight (gui_current_window);
    POINTERS_EQUAL(NULL, gui_current_window->scroll->start_line);
    test_gui_window_scroll_reset (lines[2]);
    gui_window_scroll_next_highlight (gui_current_window);
    POINTERS_EQUAL(NULL, gui_current_window->scroll->start_line);

    lines[1]->data->highlight = 1;
    lines[4]->data->highlight = 1;

    /* Previous highlights, from bottom. */
    test_gui_window_scroll_reset (NULL);
    gui_window_scroll_previous_highlight (gui_current_window);
    POINTERS_EQUAL(lines[4], gui_current_window->scroll->start_line);
    gui_window_scroll_previous_highlight (gui_current_window);
    POINTERS_EQUAL(lines[1], gui_current_window->scroll->start_line);
    gui_window_scroll_previous_highlight (gui_current_window);
    POINTERS_EQUAL(NULL, gui_current_window->scroll->start_line);

    /* Next highlights, from top. */
    test_gui_window_scroll_reset (lines[0]);
    gui_window_scroll_next_highlight (gui_current_window);
    POINTERS_EQUAL(lines[1], gui_current_window->scroll->start_line);
    gui_window_scroll_next_highlight (gui_current_window);
    POINTERS_EQUAL(lines[4], gui_current_window->scroll->start_line);
    gui_window_scroll_next_highlight (gui_current_window);
    POINTERS_EQUAL(NULL, gui_current_window->scroll->start_line);
}

/*
 * Test functions:
 *   gui_window_scroll_unread
 */

TEST(GuiWindowScroll, ScrollUnread)
{
    gui_window_scroll_unread (NULL);

    /* No read marker: no scroll. */
    gui_window_scroll_unread (gui_current_window);
    POINTERS_EQUAL(NULL, gui_current_window->scroll->start_line);

    /* Scroll to first unread line. */
    buffer->lines->last_read_line = lines[3];
    gui_window_scroll_unread (gui_current_window);
    POINTERS_EQUAL(lines[4], gui_current_window->scroll->start_line);
    LONGS_EQUAL(0, gui_current_window->scroll->first_line_displayed);

    /* First unread line filtered: next displayed line. */
    test_gui_window_scroll_reset (NULL);
    lines[4]->data->displayed = 0;
    gui_window_scroll_unread (gui_current_window);
    POINTERS_EQUAL(lines[5], gui_current_window->scroll->start_line);
    lines[4]->data->displayed = 1;

    /* All lines unread. */
    test_gui_window_scroll_reset (NULL);
    buffer->lines->last_read_line = NULL;
    buffer->lines->first_line_not_read = 1;
    gui_window_scroll_unread (gui_current_window);
    POINTERS_EQUAL(lines[0], gui_current_window->scroll->start_line);
    LONGS_EQUAL(1, gui_current_window->scroll->first_line_displayed);
    buffer->lines->first_line_not_read = 0;

    /* Read marker disabled: no scroll. */
    test_gui_window_scroll_reset (NULL);
    buffer->lines->last_read_line = lines[3];
    config_file_option_set (config_look_read_marker, "none", 1);
    gui_window_scroll_unread (gui_current_window);
    POINTERS_EQUAL(NULL, gui_current_window->scroll->start_line);
    config_file_option_reset (config_look_read_marker, 1);

    /* Read marker displayed as a char. */
    config_file_option_set (config_look_read_marker, "char", 1);
    gui_window_scroll_unread (gui_current_window);
    POINTERS_EQUAL(lines[4], gui_current_window->scroll->start_line);
    config_file_option_reset (config_look_read_marker, 1);
    test_gui_window_scroll_reset (NULL);

    /* Last line read: no scroll. */
    buffer->lines->last_read_line = lines[6];
    gui_window_scroll_unread (gui_current_window);
    POINTERS_EQUAL(NULL, gui_current_window->scroll->start_line);

    buffer->lines->last_read_line = NULL;
}

/*
 * Test functions:
 *   gui_window_search_start
 *   gui_window_search_text
 *   gui_window_search_restart
 *   gui_window_search_stop
 */

TEST(GuiWindowScroll, SearchLines)
{
    gui_window_search_start (NULL, GUI_BUFFER_SEARCH_LINES, NULL);
    gui_window_search_restart (NULL);
    gui_window_search_stop (NULL, 0);
    LONGS_EQUAL(0, gui_window_search_text (NULL));

    config_file_option_set (config_look_search_text_not_found_alert, "off", 1);

    /* Start search: input is saved and cleared. */
    gui_input_insert_string (buffer, "initial input");
    buffer->text_search_where = 0;
    gui_window_search_start (gui_current_window, GUI_BUFFER_SEARCH_LINES,
                             lines[6]);
    LONGS_EQUAL(GUI_BUFFER_SEARCH_LINES, buffer->text_search);
    LONGS_EQUAL(GUI_BUFFER_SEARCH_DIR_BACKWARD, buffer->text_search_direction);
    LONGS_EQUAL(GUI_BUFFER_SEARCH_IN_PREFIX | GUI_BUFFER_SEARCH_IN_MESSAGE,
                buffer->text_search_where);
    POINTERS_EQUAL(lines[6], gui_current_window->scroll->text_search_start_line);
    STRCMP_EQUAL("initial input", buffer->text_search_input);
    STRCMP_EQUAL("", buffer->input_buffer);

    /* No input: nothing found. */
    LONGS_EQUAL(0, gui_window_search_text (gui_current_window));

    /* Search backward from start line. */
    gui_input_insert_string (buffer, "message");
    gui_window_search_restart (gui_current_window);
    LONGS_EQUAL(1, buffer->text_search_found);
    POINTERS_EQUAL(lines[5], gui_current_window->scroll->start_line);
    LONGS_EQUAL(1, gui_window_search_text (gui_current_window));
    POINTERS_EQUAL(lines[4], gui_current_window->scroll->start_line);

    /* Search forward. */
    buffer->text_search_direction = GUI_BUFFER_SEARCH_DIR_FORWARD;
    LONGS_EQUAL(1, gui_window_search_text (gui_current_window));
    POINTERS_EQUAL(lines[5], gui_current_window->scroll->start_line);
    LONGS_EQUAL(1, gui_window_search_text (gui_current_window));
    POINTERS_EQUAL(lines[6], gui_current_window->scroll->start_line);
    LONGS_EQUAL(0, gui_window_search_text (gui_current_window));
    POINTERS_EQUAL(lines[6], gui_current_window->scroll->start_line);

    /* Text not found. */
    gui_input_insert_string (buffer, " 9");
    gui_window_search_restart (gui_current_window);
    LONGS_EQUAL(0, buffer->text_search_found);
    POINTERS_EQUAL(lines[6], gui_current_window->scroll->start_line);

    /* Search in prefix only. */
    gui_input_delete_line (buffer);
    gui_input_insert_string (buffer, "nick2");
    buffer->text_search_where = GUI_BUFFER_SEARCH_IN_PREFIX;
    gui_window_search_restart (gui_current_window);
    LONGS_EQUAL(1, buffer->text_search_found);
    POINTERS_EQUAL(lines[5], gui_current_window->scroll->start_line);
    LONGS_EQUAL(1, gui_window_search_text (gui_current_window));
    POINTERS_EQUAL(lines[3], gui_current_window->scroll->start_line);

    /* Stop search, back to initial scroll and input. */
    gui_window_search_stop (gui_current_window, 0);
    LONGS_EQUAL(GUI_BUFFER_SEARCH_DISABLED, buffer->text_search);
    POINTERS_EQUAL(lines[6], gui_current_window->scroll->start_line);
    POINTERS_EQUAL(NULL, gui_current_window->scroll->text_search_start_line);
    STRCMP_EQUAL("initial input", buffer->input_buffer);
    POINTERS_EQUAL(NULL, buffer->text_search_input);

    /* Search from bottom and stop here. */
    test_gui_window_scroll_reset (NULL);
    buffer->text_search_where = 0;
    gui_window_search_start (gui_current_window, GUI_BUFFER_SEARCH_LINES,
                             NULL);
    gui_input_insert_string (buffer, "message 2");
    gui_window_search_restart (gui_current_window);
    LONGS_EQUAL(1, buffer->text_search_found);
    POINTERS_EQUAL(lines[1], gui_current_window->scroll->start_line);
    gui_window_search_stop (gui_current_window, 1);
    POINTERS_EQUAL(lines[1], gui_current_window->scroll->start_line);
    STRCMP_EQUAL("initial input", buffer->input_buffer);

    /* Default "where" forced by option. */
    buffer->text_search_where = GUI_BUFFER_SEARCH_IN_PREFIX;
    config_file_option_set (config_look_buffer_search_force_default, "on", 1);
    config_file_option_set (config_look_buffer_search_where, "message", 1);
    gui_window_search_start (gui_current_window, GUI_BUFFER_SEARCH_LINES,
                             NULL);
    LONGS_EQUAL(GUI_BUFFER_SEARCH_IN_MESSAGE, buffer->text_search_where);
    gui_window_search_stop (gui_current_window, 0);
    config_file_option_set (config_look_buffer_search_where, "prefix", 1);
    gui_window_search_start (gui_current_window, GUI_BUFFER_SEARCH_LINES,
                             NULL);
    LONGS_EQUAL(GUI_BUFFER_SEARCH_IN_PREFIX, buffer->text_search_where);
    gui_window_search_stop (gui_current_window, 0);
    config_file_option_reset (config_look_buffer_search_where, 1);
    config_file_option_reset (config_look_buffer_search_force_default, 1);

    gui_input_delete_line (buffer);
    config_file_option_reset (config_look_search_text_not_found_alert, 1);
}

/*
 * Test functions:
 *   gui_window_search_start
 *   gui_window_search_text
 *   gui_window_search_restart
 *   gui_window_search_stop
 */

TEST(GuiWindowScroll, SearchHistory)
{
    config_file_option_set (config_look_search_text_not_found_alert, "off", 1);

    gui_history_buffer_add (buffer, "/command 1");
    gui_history_buffer_add (buffer, "text 2");
    gui_history_buffer_add (buffer, "/command 3");

    /* Start search in local history. */
    buffer->text_search_history = GUI_BUFFER_SEARCH_HISTORY_NONE;
    gui_window_search_start (gui_current_window, GUI_BUFFER_SEARCH_HISTORY,
                             NULL);
    LONGS_EQUAL(GUI_BUFFER_SEARCH_HISTORY, buffer->text_search);
    LONGS_EQUAL(GUI_BUFFER_SEARCH_DIR_BACKWARD, buffer->text_search_direction);
    LONGS_EQUAL(GUI_BUFFER_SEARCH_HISTORY_LOCAL, buffer->text_search_history);

    gui_input_insert_string (buffer, "command");
    gui_window_search_restart (gui_current_window);
    LONGS_EQUAL(1, buffer->text_search_found);
    CHECK(buffer->text_search_ptr_history);
    STRCMP_EQUAL("/command 3", buffer->text_search_ptr_history->text);

    /* Not found. */
    gui_input_delete_line (buffer);
    gui_input_insert_string (buffer, "xyz");
    gui_window_search_restart (gui_current_window);
    LONGS_EQUAL(0, buffer->text_search_found);

    /* Stop here: input replaced by the history entry found. */
    gui_input_delete_line (buffer);
    gui_input_insert_string (buffer, "text");
    gui_window_search_restart (gui_current_window);
    LONGS_EQUAL(1, buffer->text_search_found);
    gui_window_search_stop (gui_current_window, 1);
    LONGS_EQUAL(GUI_BUFFER_SEARCH_DISABLED, buffer->text_search);
    STRCMP_EQUAL("text 2", buffer->input_buffer);
    POINTERS_EQUAL(NULL, buffer->text_search_ptr_history);

    /* Global history forced by option. */
    config_file_option_set (config_look_buffer_search_force_default, "on", 1);
    config_file_option_set (config_look_buffer_search_history, "global", 1);
    gui_window_search_start (gui_current_window, GUI_BUFFER_SEARCH_HISTORY,
                             NULL);
    LONGS_EQUAL(GUI_BUFFER_SEARCH_HISTORY_GLOBAL, buffer->text_search_history);
    gui_window_search_stop (gui_current_window, 0);
    STRCMP_EQUAL("text 2", buffer->input_buffer);
    config_file_option_reset (config_look_buffer_search_history, 1);
    config_file_option_reset (config_look_buffer_search_force_default, 1);

    gui_input_delete_line (buffer);
    config_file_option_reset (config_look_search_text_not_found_alert, 1);
}

/*
 * Test functions:
 *   gui_window_page_up
 *   gui_window_page_down
 *   gui_window_scroll_up
 *   gui_window_scroll_down
 *   gui_window_scroll_top
 *   gui_window_scroll_bottom
 *   gui_window_scroll_beyond_end
 */

TEST(GuiWindowScroll, PageAndScrollFormatted)
{
    int i;

    /* 57 lines, each one displayed on a single line. */
    config_file_option_set (config_look_day_change, "off", 1);
    for (i = 0; i < 50; i++)
    {
        gui_chat_printf (buffer, "line %d", i + 8);
    }
    LONGS_EQUAL(22, gui_current_window->win_chat_height);

    /* Page up from bottom: one page of 21 lines above the last screen. */
    gui_window_page_up (gui_current_window);
    LONGS_EQUAL(14, test_gui_window_line_index (gui_current_window->scroll->start_line));
    gui_window_page_up (gui_current_window);
    LONGS_EQUAL(0, test_gui_window_line_index (gui_current_window->scroll->start_line));

    /* No page up if first line is displayed. */
    test_gui_window_scroll_reset (test_gui_window_line_at (buffer, 30));
    gui_current_window->scroll->first_line_displayed = 1;
    gui_window_page_up (gui_current_window);
    LONGS_EQUAL(30, test_gui_window_line_index (gui_current_window->scroll->start_line));

    /* Half page up. */
    test_gui_window_scroll_reset (test_gui_window_line_at (buffer, 30));
    config_file_option_set (config_look_scroll_page_percent, "50", 1);
    gui_window_page_up (gui_current_window);
    LONGS_EQUAL(20, test_gui_window_line_index (gui_current_window->scroll->start_line));
    config_file_option_reset (config_look_scroll_page_percent, 1);

    /* Page down. */
    test_gui_window_scroll_reset (buffer->lines->first_line);
    gui_window_page_down (gui_current_window);
    LONGS_EQUAL(21, test_gui_window_line_index (gui_current_window->scroll->start_line));
    gui_window_page_down (gui_current_window);
    POINTERS_EQUAL(NULL, gui_current_window->scroll->start_line);
    gui_window_page_down (gui_current_window);
    POINTERS_EQUAL(NULL, gui_current_window->scroll->start_line);

    /* Scroll up (3 lines). */
    test_gui_window_scroll_reset (NULL);
    gui_window_scroll_up (gui_current_window);
    LONGS_EQUAL(32, test_gui_window_line_index (gui_current_window->scroll->start_line));
    gui_window_scroll_up (gui_current_window);
    LONGS_EQUAL(29, test_gui_window_line_index (gui_current_window->scroll->start_line));

    /* Scroll down (3 lines). */
    gui_window_scroll_down (gui_current_window);
    LONGS_EQUAL(32, test_gui_window_line_index (gui_current_window->scroll->start_line));
    gui_window_scroll_down (gui_current_window);
    POINTERS_EQUAL(NULL, gui_current_window->scroll->start_line);

    /* Scroll to top and bottom. */
    test_gui_window_scroll_reset (NULL);
    gui_window_scroll_top (gui_current_window);
    POINTERS_EQUAL(buffer->lines->first_line,
                   gui_current_window->scroll->start_line);
    gui_window_scroll_bottom (gui_current_window);
    POINTERS_EQUAL(NULL, gui_current_window->scroll->start_line);

    /* Scroll beyond end: no scroll down possible. */
    gui_window_scroll_beyond_end (gui_current_window);
    POINTERS_EQUAL(buffer->lines->last_line,
                   gui_current_window->scroll->start_line);
    LONGS_EQUAL(-1, gui_current_window->scroll->start_line_pos);
    gui_window_scroll_down (gui_current_window);
    POINTERS_EQUAL(buffer->lines->last_line,
                   gui_current_window->scroll->start_line);
    gui_window_page_down (gui_current_window);
    POINTERS_EQUAL(buffer->lines->last_line,
                   gui_current_window->scroll->start_line);

    config_file_option_reset (config_look_day_change, 1);
}

/*
 * Test functions:
 *   gui_window_page_up
 *   gui_window_page_down
 *   gui_window_scroll_up
 *   gui_window_scroll_down
 *   gui_window_scroll_top
 *   gui_window_scroll_bottom
 */

TEST(GuiWindowScroll, PageAndScrollFree)
{
    struct t_gui_buffer *buffer_free;
    int i;

    buffer_free = gui_buffer_new_user ("test_window_scroll_free",
                                       GUI_BUFFER_TYPE_FREE);
    CHECK(buffer_free);
    gui_window_switch_to_buffer (gui_current_window, buffer_free, 1);
    for (i = 0; i < 40; i++)
    {
        gui_chat_printf_y (buffer_free, i, "line %d", i);
    }
    test_gui_window_scroll_reset (NULL);

    /* No scroll up on top of buffer. */
    gui_window_page_up (gui_current_window);
    POINTERS_EQUAL(NULL, gui_current_window->scroll->start_line);
    gui_window_scroll_up (gui_current_window);
    POINTERS_EQUAL(NULL, gui_current_window->scroll->start_line);
    gui_window_scroll_top (gui_current_window);
    POINTERS_EQUAL(NULL, gui_current_window->scroll->start_line);

    /* Page down and up. */
    gui_window_page_down (gui_current_window);
    LONGS_EQUAL(22, test_gui_window_line_index (gui_current_window->scroll->start_line));
    gui_window_page_up (gui_current_window);
    LONGS_EQUAL(0, test_gui_window_line_index (gui_current_window->scroll->start_line));

    /* Scroll down and up. */
    gui_window_scroll_down (gui_current_window);
    LONGS_EQUAL(3, test_gui_window_line_index (gui_current_window->scroll->start_line));
    gui_window_scroll_up (gui_current_window);
    LONGS_EQUAL(0, test_gui_window_line_index (gui_current_window->scroll->start_line));

    /* Scroll to bottom: last screen of buffer. */
    gui_window_scroll_bottom (gui_current_window);
    LONGS_EQUAL(18, test_gui_window_line_index (gui_current_window->scroll->start_line));
    gui_window_scroll_top (gui_current_window);
    POINTERS_EQUAL(NULL, gui_current_window->scroll->start_line);

    test_gui_window_scroll_reset (NULL);
    gui_window_switch_to_buffer (gui_current_window, buffer, 1);
    gui_buffer_close (buffer_free);
}
