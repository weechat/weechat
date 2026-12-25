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

    /* make C++ compiler happy */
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

    /* add a bar displayed only in the current window */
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

        /* close the other window or the buffer to display in this window */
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
        /* bars are changed in the old window */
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

    /* close the buffer to zoom, then the other merged buffer */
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
    /* make C++ compiler happy */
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

    /* check number of windows displaying each buffer */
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

    /* make C++ compiler happy */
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
                /* three windows */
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
    gui_layout_buffer_reset ();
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

        /* no window bar: they are not built after the signal */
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
        /* jump to buffer in hotlist, then back to initial buffer */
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

    /* layout with 3 windows */
    window = gui_window_split_horizontal (gui_current_window, 50);
    CHECK(window);
    gui_window_switch_to_buffer (window, buffer1, 1);
    window = gui_window_split_vertical (window, 50);
    CHECK(window);
    gui_window_switch_to_buffer (window, buffer2, 1);
    layout = gui_layout_alloc ("test_action");
    CHECK(layout);
    gui_layout_window_store (layout);

    /* close the window at the first build of bar item, then second, etc */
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

    /* close the window when a buffer is assigned to windows */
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
