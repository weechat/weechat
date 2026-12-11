/*
 * SPDX-FileCopyrightText: 2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* Test cursor functions */

#include "CppUTest/TestHarness.h"

#include "tests.h"
#include "tests-record.h"

extern "C"
{
#include <string.h>
#include "src/core/core-hook.h"
#include "src/core/core-string.h"
#include "src/gui/gui-bar.h"
#include "src/gui/gui-bar-window.h"
#include "src/gui/gui-buffer.h"
#include "src/gui/gui-cursor.h"
#include "src/gui/gui-input.h"
#include "src/gui/gui-window.h"
#include "src/plugins/plugin.h"

extern void gui_cursor_display_debug_info (void);
}

#define WEE_CHECK_CURSOR(__x, __y)                                      \
    LONGS_EQUAL(1, gui_cursor_mode);                                    \
    LONGS_EQUAL(__x, gui_cursor_x);                                     \
    LONGS_EQUAL(__y, gui_cursor_y);

int test_cursor_signal_start = 0;
int test_cursor_signal_stop = 0;

TEST_GROUP(GuiCursor)
{
    void setup ()
    {
        gui_cursor_mode_stop ();
        test_cursor_signal_start = 0;
        test_cursor_signal_stop = 0;
    }

    void teardown ()
    {
        gui_cursor_debug = 0;
        gui_cursor_mode_stop ();
        gui_input_delete_line (gui_current_window->buffer);
    }
};

/*
 * Return the bar window with the given bar name in the current window,
 * or the root bar window if not found in the window.
 */

struct t_gui_bar_window *
test_cursor_search_bar_window (const char *bar_name)
{
    struct t_gui_bar_window *ptr_bar_win;
    struct t_gui_bar *ptr_bar;

    for (ptr_bar_win = gui_current_window->bar_windows; ptr_bar_win;
         ptr_bar_win = ptr_bar_win->next_bar_window)
    {
        if (strcmp (ptr_bar_win->bar->name, bar_name) == 0)
            return ptr_bar_win;
    }

    ptr_bar = gui_bar_search (bar_name);
    return (ptr_bar) ? ptr_bar->bar_window : NULL;
}

/*
 * Callback for signals "cursor_start" and "cursor_stop".
 */

int
test_cursor_signal_cb (const void *pointer, void *data,
                       const char *signal, const char *type_data,
                       void *signal_data)
{
    /* Make C compiler happy. */
    (void) pointer;
    (void) data;
    (void) type_data;
    (void) signal_data;

    if (strcmp (signal, "cursor_start") == 0)
        test_cursor_signal_start++;
    else if (strcmp (signal, "cursor_stop") == 0)
        test_cursor_signal_stop++;

    return WEECHAT_RC_OK;
}

/*
 * Test functions:
 *   gui_cursor_mode_toggle
 *   gui_cursor_mode_stop
 */

TEST(GuiCursor, ModeToggle)
{
    struct t_hook *ptr_hook;

    ptr_hook = hook_signal (NULL, "cursor_*", &test_cursor_signal_cb,
                            NULL, NULL);
    CHECK(ptr_hook);

    LONGS_EQUAL(0, gui_cursor_mode);

    /* Stop when cursor mode is not enabled: nothing is done. */
    gui_cursor_mode_stop ();
    LONGS_EQUAL(0, gui_cursor_mode);
    LONGS_EQUAL(0, test_cursor_signal_stop);

    /* Start cursor mode: cursor at top left of screen. */
    gui_cursor_x = 5;
    gui_cursor_y = 5;
    gui_cursor_mode_toggle ();
    WEE_CHECK_CURSOR(0, 0);
    LONGS_EQUAL(1, test_cursor_signal_start);
    LONGS_EQUAL(0, test_cursor_signal_stop);

    /* Stop cursor mode. */
    gui_cursor_mode_toggle ();
    LONGS_EQUAL(0, gui_cursor_mode);
    LONGS_EQUAL(1, test_cursor_signal_start);
    LONGS_EQUAL(1, test_cursor_signal_stop);

    /* Start and stop cursor mode. */
    gui_cursor_mode_toggle ();
    LONGS_EQUAL(1, gui_cursor_mode);
    gui_cursor_mode_stop ();
    LONGS_EQUAL(0, gui_cursor_mode);
    LONGS_EQUAL(2, test_cursor_signal_start);
    LONGS_EQUAL(2, test_cursor_signal_stop);

    unhook (ptr_hook);
}

/*
 * Test functions:
 *   gui_cursor_debug_set
 *   gui_cursor_display_debug_info
 */

TEST(GuiCursor, Debug)
{
    struct t_gui_buffer *ptr_buffer;

    ptr_buffer = gui_current_window->buffer;

    record_start ();
    gui_cursor_debug_set (1);
    LONGS_EQUAL(1, gui_cursor_debug);
    RECORD_CHECK_MSG("core.weechat", "",
                     "Debug enabled for cursor mode (normal)", NULL);
    gui_cursor_debug_set (2);
    LONGS_EQUAL(2, gui_cursor_debug);
    RECORD_CHECK_MSG("core.weechat", "",
                     "Debug enabled for cursor mode (verbose)", NULL);
    gui_cursor_debug_set (0);
    LONGS_EQUAL(0, gui_cursor_debug);
    RECORD_CHECK_MSG("core.weechat", "",
                     "Debug disabled for cursor mode", NULL);
    record_stop ();

    /* Debug disabled: input is not changed. */
    gui_input_insert_string (ptr_buffer, "test");
    gui_cursor_move_xy (0, 0);
    gui_cursor_display_debug_info ();
    STRCMP_EQUAL("test", ptr_buffer->input_buffer);
    gui_cursor_mode_stop ();

    /* Debug enabled: info about cursor position is displayed in input. */
    gui_cursor_debug = 1;
    gui_cursor_move_xy (gui_current_window->win_chat_x,
                        gui_current_window->win_chat_y);
    CHECK(strstr (ptr_buffer->input_buffer, "window:"));
    CHECK(strstr (ptr_buffer->input_buffer, "chat: 1"));

    /* Stop cursor mode: debug info is removed from input. */
    gui_cursor_mode_stop ();
    STRCMP_EQUAL("", ptr_buffer->input_buffer);
    gui_cursor_debug = 0;
}

/*
 * Test functions:
 *   gui_cursor_move_xy
 */

TEST(GuiCursor, MoveXy)
{
    int width, height;

    width = gui_window_get_width ();
    height = gui_window_get_height ();

    /* Cursor mode is enabled if needed. */
    gui_cursor_move_xy (1, 2);
    WEE_CHECK_CURSOR(1, 2);

    gui_cursor_move_xy (width - 1, height - 1);
    WEE_CHECK_CURSOR(width - 1, height - 1);

    /* Values out of screen are limited to the screen. */
    gui_cursor_move_xy (-1, -1);
    WEE_CHECK_CURSOR(0, 0);
    gui_cursor_move_xy (-100, 1);
    WEE_CHECK_CURSOR(0, 1);
    gui_cursor_move_xy (width, height);
    WEE_CHECK_CURSOR(width - 1, height - 1);
    gui_cursor_move_xy (1, height + 100);
    WEE_CHECK_CURSOR(1, height - 1);
}

/*
 * Test functions:
 *   gui_cursor_move_add_xy
 */

TEST(GuiCursor, MoveAddXy)
{
    int width, height;

    width = gui_window_get_width ();
    height = gui_window_get_height ();

    /* Cursor mode is enabled if needed (cursor starts at 0,0). */
    gui_cursor_move_add_xy (1, 0);
    WEE_CHECK_CURSOR(1, 0);
    gui_cursor_move_add_xy (0, 1);
    WEE_CHECK_CURSOR(1, 1);
    gui_cursor_move_add_xy (-1, -1);
    WEE_CHECK_CURSOR(0, 0);

    /* Move out of screen: cursor goes to the other side. */
    gui_cursor_move_add_xy (-1, 0);
    WEE_CHECK_CURSOR(width - 1, 0);
    gui_cursor_move_add_xy (1, 0);
    WEE_CHECK_CURSOR(0, 0);
    gui_cursor_move_add_xy (0, -1);
    WEE_CHECK_CURSOR(0, height - 1);
    gui_cursor_move_add_xy (0, 1);
    WEE_CHECK_CURSOR(0, 0);
}

/*
 * Test functions:
 *   gui_cursor_move_position
 */

TEST(GuiCursor, MovePosition)
{
    struct t_gui_bar_window *ptr_bar_win;
    int x1, y1, x2, y2;

    x1 = gui_current_window->win_chat_x;
    y1 = gui_current_window->win_chat_y;
    x2 = x1 + gui_current_window->win_chat_width - 1;
    y2 = y1 + gui_current_window->win_chat_height - 1;

    /* NULL position: nothing is done. */
    gui_cursor_move_position (NULL);
    LONGS_EQUAL(0, gui_cursor_mode);

    /* Positions in chat area. */
    gui_cursor_move_xy (x1 + 1, y1 + 1);
    gui_cursor_move_position ("top_left");
    WEE_CHECK_CURSOR(x1, y1);
    gui_cursor_move_position ("top_right");
    WEE_CHECK_CURSOR(x2, y1);
    gui_cursor_move_position ("bottom_left");
    WEE_CHECK_CURSOR(x1, y2);
    gui_cursor_move_position ("bottom_right");
    WEE_CHECK_CURSOR(x2, y2);

    gui_cursor_move_xy (x1 + 1, y1 + 1);
    gui_cursor_move_position ("edge_top");
    WEE_CHECK_CURSOR(x1 + 1, y1);
    gui_cursor_move_position ("edge_bottom");
    WEE_CHECK_CURSOR(x1 + 1, y2);
    gui_cursor_move_position ("edge_left");
    WEE_CHECK_CURSOR(x1, y2);
    gui_cursor_move_position ("edge_right");
    WEE_CHECK_CURSOR(x2, y2);

    /* Invalid position: cursor is not moved. */
    gui_cursor_move_xy (x1 + 1, y1 + 1);
    gui_cursor_move_position ("xxx");
    WEE_CHECK_CURSOR(x1 + 1, y1 + 1);

    /* Positions in a bar window. */
    ptr_bar_win = test_cursor_search_bar_window ("title");
    CHECK(ptr_bar_win);
    gui_cursor_move_xy (ptr_bar_win->x, ptr_bar_win->y);
    gui_cursor_move_position ("bottom_right");
    WEE_CHECK_CURSOR(ptr_bar_win->x + ptr_bar_win->width - 1,
                     ptr_bar_win->y + ptr_bar_win->height - 1);
    gui_cursor_move_position ("top_left");
    WEE_CHECK_CURSOR(ptr_bar_win->x, ptr_bar_win->y);
}

/*
 * Test functions:
 *   gui_cursor_move_area_add_xy
 */

TEST(GuiCursor, MoveAreaAddXy)
{
    struct t_gui_bar_window *ptr_bar_title, *ptr_bar_status;
    int x1, y1;

    x1 = gui_current_window->win_chat_x;
    y1 = gui_current_window->win_chat_y;

    ptr_bar_title = test_cursor_search_bar_window ("title");
    CHECK(ptr_bar_title);
    ptr_bar_status = test_cursor_search_bar_window ("status");
    CHECK(ptr_bar_status);

    /* From chat area, area up: bar "title" (top left of bar). */
    gui_cursor_move_xy (x1 + 1, y1 + 1);
    gui_cursor_move_area_add_xy (0, -1);
    WEE_CHECK_CURSOR(ptr_bar_title->x, ptr_bar_title->y);

    /* No area above bar "title": cursor is not moved. */
    gui_cursor_move_area_add_xy (0, -1);
    WEE_CHECK_CURSOR(ptr_bar_title->x, ptr_bar_title->y);

    /* Area down: chat area (top left of chat area). */
    gui_cursor_move_area_add_xy (0, 1);
    WEE_CHECK_CURSOR(x1, y1);

    /* Area down: bar "status". */
    gui_cursor_move_area_add_xy (0, 1);
    WEE_CHECK_CURSOR(ptr_bar_status->x, ptr_bar_status->y);

    /* Area up: chat area. */
    gui_cursor_move_area_add_xy (0, -1);
    WEE_CHECK_CURSOR(x1, y1);
}

/*
 * Test functions:
 *   gui_cursor_move_area
 */

TEST(GuiCursor, MoveArea)
{
    struct t_gui_bar_window *ptr_bar_win;
    int x1, y1, x2, y2;

    x1 = gui_current_window->win_chat_x;
    y1 = gui_current_window->win_chat_y;
    x2 = x1 + gui_current_window->win_chat_width - 1;
    y2 = y1 + gui_current_window->win_chat_height - 1;

    /* Area not found. */
    LONGS_EQUAL(0, gui_cursor_move_area ("xxx", NULL));
    LONGS_EQUAL(0, gui_cursor_mode);

    /* Chat area. */
    LONGS_EQUAL(1, gui_cursor_move_area ("chat", NULL));
    WEE_CHECK_CURSOR(x1, y1);
    LONGS_EQUAL(1, gui_cursor_move_area ("chat", "bottom_right"));
    WEE_CHECK_CURSOR(x2, y2);
    LONGS_EQUAL(1, gui_cursor_move_area ("chat", "top_right"));
    WEE_CHECK_CURSOR(x2, y1);
    LONGS_EQUAL(1, gui_cursor_move_area ("chat", "bottom_left"));
    WEE_CHECK_CURSOR(x1, y2);
    LONGS_EQUAL(1, gui_cursor_move_area ("chat", "top_left"));
    WEE_CHECK_CURSOR(x1, y1);
    /* Invalid position: error, cursor is not moved. */
    LONGS_EQUAL(1, gui_cursor_move_area ("chat", "bottom_right"));
    LONGS_EQUAL(0, gui_cursor_move_area ("chat", "xxx"));
    WEE_CHECK_CURSOR(x2, y2);
    gui_cursor_mode_stop ();
    LONGS_EQUAL(0, gui_cursor_move_area ("chat", "xxx"));
    LONGS_EQUAL(0, gui_cursor_mode);

    /* Bar window in current window. */
    ptr_bar_win = test_cursor_search_bar_window ("status");
    CHECK(ptr_bar_win);
    LONGS_EQUAL(1, gui_cursor_move_area ("status", "bottom_right"));
    WEE_CHECK_CURSOR(ptr_bar_win->x + ptr_bar_win->width - 1,
                     ptr_bar_win->y + ptr_bar_win->height - 1);

    /* Root bar. */
    ptr_bar_win = test_cursor_search_bar_window ("buflist");
    if (ptr_bar_win)
    {
        LONGS_EQUAL(1, gui_cursor_move_area ("buflist", NULL));
        WEE_CHECK_CURSOR(ptr_bar_win->x, ptr_bar_win->y);
    }
}
