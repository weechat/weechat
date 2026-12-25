/*
 * SPDX-FileCopyrightText: 2022-2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* Test bar window functions */

#include "CppUTest/TestHarness.h"

extern "C"
{
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "src/core/core-config-file.h"
#include "src/core/core-hook.h"
#include "src/core/core-infolist.h"
#include "src/gui/gui-bar.h"
#include "src/gui/gui-bar-item.h"
#include "src/gui/gui-bar-window.h"
#include "src/gui/gui-buffer.h"
#include "src/gui/gui-color.h"
#include "src/gui/gui-window.h"

extern int gui_bar_window_coords_item_valid (struct t_gui_bar_window *bar_window,
                                             int item, int subitem);
extern void gui_bar_window_remove_item_markers (char *string);
extern int gui_bar_window_content_refresh (struct t_gui_bar_window *bar_window,
                                           struct t_gui_window *window);
extern int gui_bar_window_item_is_spacer (const char *item);
extern int gui_bar_window_get_max_size_in_window (struct t_gui_bar_window *bar_window,
                                                  struct t_gui_window *window);
extern int gui_bar_window_get_max_size (struct t_gui_bar_window *bar_window,
                                        struct t_gui_window *window);
}

#define WEE_CHECK_FILLING(__expected)                                   \
    str = gui_bar_window_content_get_with_filling (bar_window,          \
                                                   gui_current_window,  \
                                                   &num_spacers);       \
    CHECK(str);                                                         \
    str_decoded = gui_color_decode (str, NULL);                         \
    STRCMP_EQUAL(__expected, str_decoded);                              \
    free (str_decoded);                                                 \
    free (str);

#define WEE_SEARCH_BY_XY(__x, __y)                                      \
    ptr_bar_window = NULL;                                              \
    bar_item = NULL;                                                    \
    bar_item_line = -2;                                                 \
    bar_item_col = -2;                                                  \
    buffer = NULL;                                                      \
    gui_bar_window_search_by_xy (gui_current_window, __x, __y,          \
                                 &ptr_bar_window, &bar_item,            \
                                 &bar_item_line, &bar_item_col,         \
                                 &buffer);

char *test_gui_bar_window_content[2] = { NULL, NULL };
struct t_gui_bar_item *test_gui_bar_window_items[2] = { NULL, NULL };

/*
 * Build the content of a test bar item (pointer is the index of item).
 */

char *
test_gui_bar_window_item_cb (const void *pointer, void *data,
                         struct t_gui_bar_item *item,
                         struct t_gui_window *window,
                         struct t_gui_buffer *buffer,
                         struct t_hashtable *extra_info)
{
    const char *content;

    (void) data;
    (void) item;
    (void) window;
    (void) buffer;
    (void) extra_info;

    content = test_gui_bar_window_content[(pointer) ? 1 : 0];
    return (content) ? strdup (content) : NULL;
}

/*
 * Create the test bar items "test_bw_item1" and "test_bw_item2".
 */

void
test_gui_bar_window_items_new ()
{
    test_gui_bar_window_items[0] = gui_bar_item_new (
        NULL, "test_bw_item1", &test_gui_bar_window_item_cb, NULL, NULL);
    test_gui_bar_window_items[1] = gui_bar_item_new (
        NULL, "test_bw_item2", &test_gui_bar_window_item_cb, (void *)1, NULL);
}

/*
 * Set the content of a test bar item.
 */

void
test_gui_bar_window_set_content (int index, const char *content)
{
    free (test_gui_bar_window_content[index]);
    test_gui_bar_window_content[index] = (content) ? strdup (content) : NULL;
    gui_bar_item_update ((index == 0) ? "test_bw_item1" : "test_bw_item2");
}

/*
 * Free the test bar items and their content.
 */

void
test_gui_bar_window_items_free ()
{
    int i;

    for (i = 0; i < 2; i++)
    {
        gui_bar_item_free (test_gui_bar_window_items[i]);
        test_gui_bar_window_items[i] = NULL;
        free (test_gui_bar_window_content[i]);
        test_gui_bar_window_content[i] = NULL;
    }
}

/*
 * Create a test bar of type "window".
 */

struct t_gui_bar *
test_gui_bar_window_bar_new (const char *position, const char *filling,
                         const char *size, const char *items)
{
    return gui_bar_new ("test_bw", "off", "0", "window", "", position,
                        filling, filling, size, "0",
                        "default", "default", "default", "default",
                        "off", items);
}

/* Actions done by the callback of the test bar item "test_bw_action". */
enum t_test_gui_bar_window_action
{
    TEST_ACTION_NONE = 0,
    TEST_ACTION_CLOSE_BUFFER,
    TEST_ACTION_CLOSE_WINDOW,
    TEST_ACTION_FREE_BAR,
    TEST_NUM_ACTIONS,
};

enum t_test_gui_bar_window_action test_gui_bar_window_action = TEST_ACTION_NONE;
struct t_gui_bar_item *test_gui_bar_window_item_action = NULL;

/*
 * Callback of bar item "test_bw_action": do the action once, if the buffer
 * is "test_bw", and return the name of the buffer.
 */

char *
test_gui_bar_window_item_action_cb (const void *pointer, void *data,
                                    struct t_gui_bar_item *item,
                                    struct t_gui_window *window,
                                    struct t_gui_buffer *buffer,
                                    struct t_hashtable *extra_info)
{
    enum t_test_gui_bar_window_action action;
    char *name;

    (void) pointer;
    (void) data;
    (void) item;
    (void) extra_info;

    if (!buffer)
        return NULL;

    name = strdup (buffer->name);

    if (strcmp (buffer->name, "test_bw") == 0)
    {
        action = test_gui_bar_window_action;
        test_gui_bar_window_action = TEST_ACTION_NONE;
        if (action == TEST_ACTION_CLOSE_BUFFER)
            gui_buffer_close (buffer);
        else if (action == TEST_ACTION_CLOSE_WINDOW)
        {
            /* Merge the other window: "window" is closed. */
            gui_window_merge ((window == gui_windows) ?
                              window->next_window : gui_windows);
        }
        else if (action == TEST_ACTION_FREE_BAR)
            gui_bar_free (gui_bar_search ("test_bw"));
    }

    return name;
}

TEST_GROUP(GuiBarWindow)
{
    void teardown ()
    {
        struct t_gui_bar *ptr_bar;

        /* Free test bar and items (if a test failed before freeing them). */
        ptr_bar = gui_bar_search ("test_bw");
        if (ptr_bar)
            gui_bar_free (ptr_bar);
        test_gui_bar_window_items_free ();
        gui_bar_item_free (test_gui_bar_window_item_action);
        test_gui_bar_window_item_action = NULL;
        test_gui_bar_window_action = TEST_ACTION_NONE;
    }
};

/*
 * Test functions:
 *   gui_bar_window_valid
 */

TEST(GuiBarWindow, Valid)
{
    int dummy;

    LONGS_EQUAL(0, gui_bar_window_valid (NULL));
    LONGS_EQUAL(0, gui_bar_window_valid ((struct t_gui_bar_window *)0x1));

    LONGS_EQUAL(1, gui_bar_window_valid (gui_windows->bar_windows));

    /* Stack address: it can never be a bar window (allocated on heap). */
    LONGS_EQUAL(0, gui_bar_window_valid ((struct t_gui_bar_window *)&dummy));
}

/*
 * Test functions:
 *   gui_bar_window_search_bar
 */

TEST(GuiBarWindow, SearchBar)
{
    struct t_gui_bar *bar;
    struct t_gui_bar_window *bar_window;

    bar = test_gui_bar_window_bar_new ("top", "horizontal", "1", "time");
    CHECK(bar);

    POINTERS_EQUAL(NULL, gui_bar_window_search_bar (NULL, bar));
    POINTERS_EQUAL(NULL, gui_bar_window_search_bar (gui_current_window, NULL));

    bar_window = gui_bar_window_search_bar (gui_current_window, bar);
    CHECK(bar_window);
    POINTERS_EQUAL(bar, bar_window->bar);

    gui_bar_free (bar);
    POINTERS_EQUAL(NULL, gui_bar_window_search_bar (gui_current_window, bar));
}

/*
 * Test functions:
 *   gui_bar_window_coords_item_valid
 */

TEST(GuiBarWindow, CoordsItemValid)
{
    struct t_gui_bar *bar;
    struct t_gui_bar_window *bar_window;

    bar = test_gui_bar_window_bar_new ("top", "horizontal", "1",
                                   "time,buffer_name+buffer_number");
    CHECK(bar);
    bar_window = gui_bar_window_search_bar (gui_current_window, bar);
    CHECK(bar_window);

    LONGS_EQUAL(0, gui_bar_window_coords_item_valid (bar_window, -1, -1));
    LONGS_EQUAL(0, gui_bar_window_coords_item_valid (bar_window, -1, 0));
    LONGS_EQUAL(0, gui_bar_window_coords_item_valid (bar_window, 0, -1));
    LONGS_EQUAL(0, gui_bar_window_coords_item_valid (bar_window, 0, 1));
    LONGS_EQUAL(0, gui_bar_window_coords_item_valid (bar_window, 1, 2));
    LONGS_EQUAL(0, gui_bar_window_coords_item_valid (bar_window, 2, 0));
    LONGS_EQUAL(0, gui_bar_window_coords_item_valid (bar_window, 100, 0));

    LONGS_EQUAL(1, gui_bar_window_coords_item_valid (bar_window, 0, 0));
    LONGS_EQUAL(1, gui_bar_window_coords_item_valid (bar_window, 1, 0));
    LONGS_EQUAL(1, gui_bar_window_coords_item_valid (bar_window, 1, 1));

    gui_bar_free (bar);
}

/*
 * Test functions:
 *   gui_bar_window_search_by_xy
 */

TEST(GuiBarWindow, SearchByXy)
{
    struct t_gui_bar *bar;
    struct t_gui_bar_window *bar_window, *ptr_bar_window;
    struct t_gui_buffer *buffer;
    char *bar_item, content[256];
    int bar_item_line, bar_item_col, x, y;

    test_gui_bar_window_items_new ();

    /* Outside of any bar (chat area). */
    WEE_SEARCH_BY_XY(gui_current_window->win_chat_x,
                     gui_current_window->win_chat_y + 2);
    POINTERS_EQUAL(NULL, ptr_bar_window);
    POINTERS_EQUAL(NULL, bar_item);
    LONGS_EQUAL(-1, bar_item_line);
    LONGS_EQUAL(-1, bar_item_col);

    /* Horizontal filling: items found with coordinates. */
    bar = test_gui_bar_window_bar_new ("top", "horizontal", "0",
                                   "test_bw_item1,@core.weechat:test_bw_item2");
    CHECK(bar);
    bar_window = gui_bar_window_search_bar (gui_current_window, bar);
    CHECK(bar_window);
    test_gui_bar_window_set_content (0, "abc");
    test_gui_bar_window_set_content (1, "def");
    gui_bar_window_draw (bar_window, gui_current_window);
    x = bar_window->x;
    y = bar_window->y;
    WEE_SEARCH_BY_XY(x + 1, y);
    POINTERS_EQUAL(bar_window, ptr_bar_window);
    STRCMP_EQUAL("test_bw_item1", bar_item);
    LONGS_EQUAL(0, bar_item_line);
    LONGS_EQUAL(1, bar_item_col);
    POINTERS_EQUAL(NULL, buffer);
    WEE_SEARCH_BY_XY(x + 5, y);
    STRCMP_EQUAL("test_bw_item2", bar_item);
    LONGS_EQUAL(0, bar_item_line);
    LONGS_EQUAL(1, bar_item_col);
    POINTERS_EQUAL(gui_buffer_search_main (), buffer);
    WEE_SEARCH_BY_XY(x + 50, y);
    POINTERS_EQUAL(bar_window, ptr_bar_window);
    POINTERS_EQUAL(NULL, bar_item);

    /* Horizontal filling: invalid item/sub-item indexes in coordinates. */
    gui_bar_window_coords_free (bar_window);
    gui_bar_window_coords_add (bar_window, 5, 0, 0, x, y);
    gui_bar_window_coords_add (bar_window, 0, 3, 0, x + 2, y);
    gui_bar_window_coords_add (bar_window, -1, -1, 0, x + 4, y);
    gui_bar_window_coords_add (bar_window, 1, 0, 0, x + 6, y);
    gui_bar_window_coords_add (bar_window, 7, 7, 0, x + 8, y);
    WEE_SEARCH_BY_XY(x + 1, y);
    POINTERS_EQUAL(bar_window, ptr_bar_window);
    POINTERS_EQUAL(NULL, bar_item);
    POINTERS_EQUAL(NULL, buffer);
    WEE_SEARCH_BY_XY(x + 3, y);
    POINTERS_EQUAL(NULL, bar_item);
    POINTERS_EQUAL(NULL, buffer);
    WEE_SEARCH_BY_XY(x + 5, y);
    POINTERS_EQUAL(NULL, bar_item);
    POINTERS_EQUAL(NULL, buffer);
    WEE_SEARCH_BY_XY(x + 7, y);
    STRCMP_EQUAL("test_bw_item2", bar_item);
    POINTERS_EQUAL(gui_buffer_search_main (), buffer);
    WEE_SEARCH_BY_XY(x + 9, y);
    POINTERS_EQUAL(NULL, bar_item);
    gui_bar_free (bar);

    /* Vertical filling: one line per line of item. */
    bar = test_gui_bar_window_bar_new ("top", "vertical", "0",
                                   "test_bw_item1,test_bw_item2");
    CHECK(bar);
    bar_window = gui_bar_window_search_bar (gui_current_window, bar);
    test_gui_bar_window_set_content (0, "l1\nl2");
    test_gui_bar_window_set_content (1, "m1");
    gui_bar_window_draw (bar_window, gui_current_window);
    LONGS_EQUAL(3, bar_window->height);
    x = bar_window->x;
    y = bar_window->y;
    WEE_SEARCH_BY_XY(x, y);
    STRCMP_EQUAL("test_bw_item1", bar_item);
    LONGS_EQUAL(0, bar_item_line);
    WEE_SEARCH_BY_XY(x + 1, y + 1);
    STRCMP_EQUAL("test_bw_item1", bar_item);
    LONGS_EQUAL(1, bar_item_line);
    LONGS_EQUAL(1, bar_item_col);
    WEE_SEARCH_BY_XY(x, y + 2);
    STRCMP_EQUAL("test_bw_item2", bar_item);
    LONGS_EQUAL(0, bar_item_line);
    gui_bar_free (bar);

    /* Columns: 3 lines of 30 chars, 2 columns of 31 chars on 2 lines. */
    snprintf (content, sizeof (content), "%030d\n%030d\n%030d", 1, 2, 3);
    test_gui_bar_window_set_content (0, content);
    test_gui_bar_window_set_content (1, NULL);

    bar = test_gui_bar_window_bar_new ("top", "columns_horizontal", "0",
                                   "test_bw_item1,test_bw_item2");
    CHECK(bar);
    bar_window = gui_bar_window_search_bar (gui_current_window, bar);
    gui_bar_window_draw (bar_window, gui_current_window);
    LONGS_EQUAL(31, bar_window->screen_col_size);
    LONGS_EQUAL(2, bar_window->screen_lines);
    x = bar_window->x;
    y = bar_window->y;
    WEE_SEARCH_BY_XY(x + 31, y);
    STRCMP_EQUAL("test_bw_item1", bar_item);
    LONGS_EQUAL(1, bar_item_line);
    LONGS_EQUAL(0, bar_item_col);
    WEE_SEARCH_BY_XY(x + 2, y + 1);
    STRCMP_EQUAL("test_bw_item1", bar_item);
    LONGS_EQUAL(2, bar_item_line);
    LONGS_EQUAL(2, bar_item_col);
    WEE_SEARCH_BY_XY(x + 33, y + 1);
    POINTERS_EQUAL(NULL, bar_item);
    gui_bar_free (bar);

    bar = test_gui_bar_window_bar_new ("top", "columns_vertical", "0",
                                   "test_bw_item1,test_bw_item2");
    CHECK(bar);
    bar_window = gui_bar_window_search_bar (gui_current_window, bar);
    gui_bar_window_draw (bar_window, gui_current_window);
    x = bar_window->x;
    y = bar_window->y;
    WEE_SEARCH_BY_XY(x + 31, y);
    STRCMP_EQUAL("test_bw_item1", bar_item);
    LONGS_EQUAL(2, bar_item_line);
    WEE_SEARCH_BY_XY(x + 32, y);
    LONGS_EQUAL(1, bar_item_col);
    WEE_SEARCH_BY_XY(x, y + 1);
    STRCMP_EQUAL("test_bw_item1", bar_item);
    LONGS_EQUAL(1, bar_item_line);
    gui_bar_free (bar);

    test_gui_bar_window_items_free ();
}

/*
 * Test functions:
 *   gui_bar_window_get_size
 */

TEST(GuiBarWindow, GetSize)
{
    struct t_gui_bar *bar;
    struct t_gui_bar_window *bar_window;
    int size_top, size_before;

    LONGS_EQUAL(0, gui_bar_window_get_size (NULL, NULL, GUI_BAR_POSITION_TOP));

    size_top = gui_bar_window_get_size (NULL, gui_current_window,
                                        GUI_BAR_POSITION_TOP);

    bar = test_gui_bar_window_bar_new ("top", "horizontal", "2", "time");
    CHECK(bar);
    bar_window = gui_bar_window_search_bar (gui_current_window, bar);
    CHECK(bar_window);
    LONGS_EQUAL(2, bar_window->height);

    /* Size of bars before the test bar, then with test bar. */
    size_before = gui_bar_window_get_size (bar, gui_current_window,
                                           GUI_BAR_POSITION_TOP);
    CHECK(size_before <= size_top);
    LONGS_EQUAL(size_top + 2,
                gui_bar_window_get_size (NULL, gui_current_window,
                                         GUI_BAR_POSITION_TOP));

    /* Separator counts for 1. */
    config_file_option_set (bar->options[GUI_BAR_OPTION_SEPARATOR], "on", 1);
    LONGS_EQUAL(size_top + 3,
                gui_bar_window_get_size (NULL, gui_current_window,
                                         GUI_BAR_POSITION_TOP));

    /* Hidden bar is ignored. */
    config_file_option_set (bar->options[GUI_BAR_OPTION_HIDDEN], "on", 1);
    LONGS_EQUAL(size_top,
                gui_bar_window_get_size (NULL, gui_current_window,
                                         GUI_BAR_POSITION_TOP));

    gui_bar_free (bar);
}

/*
 * Test functions:
 *   gui_bar_window_calculate_pos_size
 */

TEST(GuiBarWindow, CalculatePosSize)
{
    struct t_gui_bar *bar;
    struct t_gui_bar_window *bar_window;
    int size_top, size_bottom;

    gui_bar_window_calculate_pos_size (NULL, NULL);

    size_top = gui_bar_window_get_size (NULL, gui_current_window,
                                        GUI_BAR_POSITION_TOP);
    size_bottom = gui_bar_window_get_size (NULL, gui_current_window,
                                           GUI_BAR_POSITION_BOTTOM);

    /* Top: below the other top bars. */
    bar = test_gui_bar_window_bar_new ("top", "horizontal", "2", "time");
    CHECK(bar);
    bar_window = gui_bar_window_search_bar (gui_current_window, bar);
    CHECK(bar_window);
    LONGS_EQUAL(gui_current_window->win_x, bar_window->x);
    LONGS_EQUAL(gui_current_window->win_y + size_top, bar_window->y);
    LONGS_EQUAL(gui_current_window->win_width, bar_window->width);
    LONGS_EQUAL(2, bar_window->height);
    gui_bar_free (bar);

    /* Bottom: above the other bottom bars. */
    bar = test_gui_bar_window_bar_new ("bottom", "horizontal", "2", "time");
    CHECK(bar);
    bar_window = gui_bar_window_search_bar (gui_current_window, bar);
    CHECK(bar_window);
    LONGS_EQUAL(gui_current_window->win_y + gui_current_window->win_height
                - size_bottom - 2,
                bar_window->y);
    LONGS_EQUAL(gui_current_window->win_width, bar_window->width);
    LONGS_EQUAL(2, bar_window->height);
    gui_bar_free (bar);

    /* Left: between top and bottom bars. */
    bar = test_gui_bar_window_bar_new ("left", "vertical", "5", "time");
    CHECK(bar);
    bar_window = gui_bar_window_search_bar (gui_current_window, bar);
    CHECK(bar_window);
    LONGS_EQUAL(gui_current_window->win_x, bar_window->x);
    LONGS_EQUAL(gui_current_window->win_y + size_top, bar_window->y);
    LONGS_EQUAL(5, bar_window->width);
    LONGS_EQUAL(gui_current_window->win_height - size_top - size_bottom,
                bar_window->height);
    gui_bar_free (bar);

    /* Right. */
    bar = test_gui_bar_window_bar_new ("right", "vertical", "5", "time");
    CHECK(bar);
    bar_window = gui_bar_window_search_bar (gui_current_window, bar);
    CHECK(bar_window);
    LONGS_EQUAL(gui_current_window->win_x + gui_current_window->win_width - 5,
                bar_window->x);
    LONGS_EQUAL(5, bar_window->width);
    gui_bar_free (bar);

    /* Not enough space: bar window is not displayed. */
    bar = test_gui_bar_window_bar_new ("right", "vertical", "5", "time");
    CHECK(bar);
    bar_window = gui_bar_window_search_bar (gui_current_window, bar);
    CHECK(bar_window);
    bar_window->current_size = gui_current_window->win_width + 10;
    gui_bar_window_calculate_pos_size (bar_window, gui_current_window);
    LONGS_EQUAL(-1, bar_window->x);
    LONGS_EQUAL(-1, bar_window->y);
    LONGS_EQUAL(0, bar_window->width);
    LONGS_EQUAL(0, bar_window->height);
    gui_bar_free (bar);
}

/*
 * Test functions:
 *   gui_bar_window_find_pos
 */

TEST(GuiBarWindow, FindPos)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_bar_window_content_alloc
 */

TEST(GuiBarWindow, ContentAlloc)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_bar_window_content_free
 */

TEST(GuiBarWindow, ContentFree)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_bar_window_remove_item_markers
 */

TEST(GuiBarWindow, RemoveItemMarkers)
{
    char string[256], str_start_item[16], str_start_line_item[16];
    char str_spacer[16], expected[256];

    snprintf (str_start_item, sizeof (str_start_item), "%c%c%c",
              GUI_COLOR_COLOR_CHAR, GUI_COLOR_BAR_CHAR,
              GUI_COLOR_BAR_START_ITEM);
    snprintf (str_start_line_item, sizeof (str_start_line_item), "%c%c%c",
              GUI_COLOR_COLOR_CHAR, GUI_COLOR_BAR_CHAR,
              GUI_COLOR_BAR_START_LINE_ITEM);
    snprintf (str_spacer, sizeof (str_spacer), "%c%c%c",
              GUI_COLOR_COLOR_CHAR, GUI_COLOR_BAR_CHAR,
              GUI_COLOR_BAR_SPACER);

    gui_bar_window_remove_item_markers (NULL);

    string[0] = '\0';
    gui_bar_window_remove_item_markers (string);
    STRCMP_EQUAL("", string);

    strcpy (string, "abc");
    gui_bar_window_remove_item_markers (string);
    STRCMP_EQUAL("abc", string);

    /* Only markers. */
    snprintf (string, sizeof (string), "%s%s%s",
              str_start_item, str_start_line_item, str_start_item);
    gui_bar_window_remove_item_markers (string);
    STRCMP_EQUAL("", string);

    /* Markers removed, other color codes and bar codes kept. */
    snprintf (string, sizeof (string), "%sa%sb%s%s%sc%s",
              str_start_item, str_start_line_item, gui_color_get_custom ("red"),
              str_spacer, str_start_item, str_start_line_item);
    snprintf (expected, sizeof (expected), "ab%s%sc",
              gui_color_get_custom ("red"), str_spacer);
    gui_bar_window_remove_item_markers (string);
    STRCMP_EQUAL(expected, string);

    /* Markers created by the removal of other markers: removed. */
    snprintf (string, sizeof (string), "%c%sbi",
              GUI_COLOR_COLOR_CHAR, str_start_item);
    gui_bar_window_remove_item_markers (string);
    STRCMP_EQUAL("", string);
    snprintf (string, sizeof (string), "%c%c%si",
              GUI_COLOR_COLOR_CHAR, GUI_COLOR_BAR_CHAR, str_start_item);
    gui_bar_window_remove_item_markers (string);
    STRCMP_EQUAL("", string);
    snprintf (string, sizeof (string), "a%c%c%c%sbibibl",
              GUI_COLOR_COLOR_CHAR, GUI_COLOR_COLOR_CHAR, GUI_COLOR_COLOR_CHAR,
              str_start_line_item);
    gui_bar_window_remove_item_markers (string);
    STRCMP_EQUAL("a", string);

    /* Incomplete marker at the end of string: kept. */
    snprintf (string, sizeof (string), "a%c%c",
              GUI_COLOR_COLOR_CHAR, GUI_COLOR_BAR_CHAR);
    snprintf (expected, sizeof (expected), "%s", string);
    gui_bar_window_remove_item_markers (string);
    STRCMP_EQUAL(expected, string);
}

/*
 * Test functions:
 *   gui_bar_window_content_build_item
 */

TEST(GuiBarWindow, ContentBuildItem)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_bar_window_content_build
 */

TEST(GuiBarWindow, ContentBuild)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_bar_window_content_refresh
 */

TEST(GuiBarWindow, ContentRefresh)
{
    struct t_gui_bar *bar;
    struct t_gui_bar_window *bar_window;

    LONGS_EQUAL(0, gui_bar_window_content_refresh (NULL, NULL));

    test_gui_bar_window_items_new ();
    bar = test_gui_bar_window_bar_new ("top", "horizontal", "0",
                                       "test_bw_item1,test_bw_item2");
    CHECK(bar);
    bar_window = gui_bar_window_search_bar (gui_current_window, bar);
    CHECK(bar_window);

    test_gui_bar_window_set_content (0, "abc");
    LONGS_EQUAL(1, bar_window->items_refresh_needed[0][0]);
    LONGS_EQUAL(1, gui_bar_window_content_refresh (bar_window,
                                                   gui_current_window));
    LONGS_EQUAL(0, bar_window->items_refresh_needed[0][0]);
    LONGS_EQUAL(0, bar_window->items_refresh_needed[1][0]);
    STRCMP_EQUAL("abc", bar_window->items_content[0][0]);
    POINTERS_EQUAL(NULL, bar_window->items_content[1][0]);

    /* No refresh needed: content is not changed. */
    test_gui_bar_window_set_content (0, "def");
    bar_window->items_refresh_needed[0][0] = 0;
    LONGS_EQUAL(1, gui_bar_window_content_refresh (bar_window,
                                                   gui_current_window));
    STRCMP_EQUAL("abc", bar_window->items_content[0][0]);

    gui_bar_free (bar);
    test_gui_bar_window_items_free ();
}

/*
 * Test functions:
 *   gui_bar_item_get_value (action in callback)
 *   gui_bar_window_content_build_item (action in callback)
 *   gui_bar_window_content_build (action in callback)
 *   gui_bar_window_content_refresh (action in callback)
 *   gui_bar_window_draw (action in callback)
 *   gui_bar_draw (action in callback)
 *   gui_bar_window_content_reset (action in callback)
 *   gui_bar_content_reset_bar_windows (action in callback)
 *   gui_bar_config_change_items (action in callback)
 *   gui_bar_set (action in callback)
 *   gui_bar_scroll (action in callback)
 *   gui_window_switch_to_buffer (action in callback)
 *
 * The callback of a bar item closes the buffer displayed, closes the window or
 * removes the bar.
 */

TEST(GuiBarWindow, ActionInItemCallback)
{
    struct t_gui_bar *bar;
    struct t_gui_bar_window *bar_window;
    struct t_gui_buffer *buffer, *old_buffer;
    struct t_gui_window *window;
    int action, step;

    test_gui_bar_window_items_new ();
    test_gui_bar_window_item_action = gui_bar_item_new (
        NULL, "test_bw_action", &test_gui_bar_window_item_action_cb,
        NULL, NULL);
    old_buffer = gui_current_window->buffer;

    for (action = TEST_ACTION_CLOSE_BUFFER; action < TEST_NUM_ACTIONS;
         action++)
    {
        for (step = 0; step < 4; step++)
        {
            bar = test_gui_bar_window_bar_new (
                "top", "horizontal", "0",
                "test_bw_item1,[test_bw_action]+test_bw_action,test_bw_item2");
            CHECK(bar);
            buffer = gui_buffer_new_user ("test_bw", GUI_BUFFER_TYPE_DEFAULT);
            CHECK(buffer);
            window = gui_current_window;
            if (action == TEST_ACTION_CLOSE_WINDOW)
            {
                window = gui_window_split_horizontal (gui_current_window, 50);
                CHECK(window);
                gui_window_switch (window);
            }
            POINTERS_EQUAL(window, gui_current_window);

            /*
             * Action when switching to buffer, drawing the bar, setting items
             * or scrolling the bar.
             */
            if (step > 0)
            {
                gui_window_switch_to_buffer (window, buffer, 1);
                POINTERS_EQUAL(buffer, window->buffer);
            }
            test_gui_bar_window_action =
                (enum t_test_gui_bar_window_action)action;
            switch (step)
            {
                case 0:
                    gui_window_switch_to_buffer (window, buffer, 1);
                    break;
                case 1:
                    gui_bar_item_update ("test_bw_action");
                    gui_bar_draw (bar);
                    break;
                case 2:
                    LONGS_EQUAL(
                        1,
                        gui_bar_set (
                            bar, "items",
                            "test_bw_item2,"
                            "[test_bw_action]+test_bw_action,"
                            "test_bw_item1"));
                    break;
                case 3:
                    gui_bar_item_update ("test_bw_action");
                    LONGS_EQUAL(1, gui_bar_scroll (bar, window, "x+1"));
                    break;
            }
            LONGS_EQUAL(TEST_ACTION_NONE, test_gui_bar_window_action);

            LONGS_EQUAL((action == TEST_ACTION_CLOSE_BUFFER) ? 0 : 1,
                        gui_buffer_valid (buffer));
            LONGS_EQUAL((action == TEST_ACTION_CLOSE_WINDOW) ? 0 : 1,
                        gui_window_valid (window));
            LONGS_EQUAL((action == TEST_ACTION_FREE_BAR) ? 0 : 1,
                        gui_bar_valid (bar));
            if (action == TEST_ACTION_CLOSE_BUFFER)
            {
                /* The content of bar is the one of the buffer displayed. */
                POINTERS_EQUAL(old_buffer, window->buffer);
                bar_window = gui_bar_window_search_bar (window, bar);
                CHECK(bar_window);
                LONGS_EQUAL(3, bar_window->items_count);
                LONGS_EQUAL(2, bar_window->items_subcount[1]);
                CHECK(strstr (bar_window->items_content[1][0],
                              old_buffer->name));
                STRCMP_EQUAL(old_buffer->name,
                             bar_window->items_content[1][1]);
            }

            if (gui_buffer_valid (buffer))
                gui_buffer_close (buffer);
            if (gui_bar_valid (bar))
                gui_bar_free (bar);
            gui_window_switch_to_buffer (gui_current_window, old_buffer, 1);
        }
    }
}

/*
 * Modifier callback: close the buffer "test_bw".
 */

char *
test_gui_bar_window_modifier_close_cb (const void *pointer, void *data,
                                       const char *modifier,
                                       const char *modifier_data,
                                       const char *string)
{
    /* Make C++ compiler happy. */
    (void) pointer;
    (void) data;
    (void) modifier;
    (void) modifier_data;

    gui_buffer_close (gui_buffer_search ("core", "test_bw"));

    return strdup (string);
}

/*
 * Test functions:
 *   gui_bar_item_input_text_cb (buffer closed by a modifier callback)
 */

TEST(GuiBarWindow, InputTextBufferClosedByModifier)
{
    const char *modifiers[] = { "input_text_display",
                                "input_text_display_with_cursor", NULL };
    struct t_gui_bar *bar;
    struct t_gui_bar_window *bar_window;
    struct t_gui_buffer *buffer, *old_buffer;
    struct t_hook *hook;
    int i;

    bar = test_gui_bar_window_bar_new ("top", "horizontal", "0", "input_text");
    CHECK(bar);
    old_buffer = gui_current_window->buffer;

    for (i = 0; modifiers[i]; i++)
    {
        buffer = gui_buffer_new_user ("test_bw", GUI_BUFFER_TYPE_DEFAULT);
        CHECK(buffer);
        hook = hook_modifier (NULL, modifiers[i],
                              &test_gui_bar_window_modifier_close_cb,
                              NULL, NULL);
        CHECK(hook);
        gui_window_switch_to_buffer (gui_current_window, buffer, 1);
        unhook (hook);
        LONGS_EQUAL(0, gui_buffer_valid (buffer));
        POINTERS_EQUAL(old_buffer, gui_current_window->buffer);
        bar_window = gui_bar_window_search_bar (gui_current_window, bar);
        CHECK(bar_window);
        CHECK(bar_window->items_content[0][0]);
    }

    gui_bar_free (bar);
}

/*
 * Test functions:
 *   gui_bar_window_item_is_spacer
 */

TEST(GuiBarWindow, ItemIsSpacer)
{
    char str_spacer[16];

    LONGS_EQUAL(0, gui_bar_window_item_is_spacer (NULL));
    LONGS_EQUAL(0, gui_bar_window_item_is_spacer (""));

    snprintf (str_spacer, sizeof (str_spacer),
              "%c",
              GUI_COLOR_COLOR_CHAR);
    LONGS_EQUAL(0, gui_bar_window_item_is_spacer (str_spacer));

    snprintf (str_spacer, sizeof (str_spacer),
              "%c%c",
              GUI_COLOR_COLOR_CHAR,
              GUI_COLOR_BAR_CHAR);
    LONGS_EQUAL(0, gui_bar_window_item_is_spacer (str_spacer));

    snprintf (str_spacer, sizeof (str_spacer),
              "%c%c%c",
              GUI_COLOR_COLOR_CHAR,
              GUI_COLOR_BAR_CHAR,
              GUI_COLOR_BAR_SPACER);
    LONGS_EQUAL(1, gui_bar_window_item_is_spacer (str_spacer));

    snprintf (str_spacer, sizeof (str_spacer),
              "%c%c%c ",
              GUI_COLOR_COLOR_CHAR,
              GUI_COLOR_BAR_CHAR,
              GUI_COLOR_BAR_SPACER);
    LONGS_EQUAL(0, gui_bar_window_item_is_spacer (str_spacer));
}

/*
 * Test functions:
 *   gui_bar_window_content_get_with_filling
 */

TEST(GuiBarWindow, ContentGetWithFilling)
{
    struct t_gui_bar *bar;
    struct t_gui_bar_window *bar_window;
    char *str, *str_decoded, content[256], expected[256];
    int num_spacers;

    num_spacers = -1;
    POINTERS_EQUAL(NULL,
                   gui_bar_window_content_get_with_filling (NULL, NULL,
                                                            &num_spacers));
    LONGS_EQUAL(0, num_spacers);

    test_gui_bar_window_items_new ();

    /* Horizontal filling: items separated by a space. */
    bar = test_gui_bar_window_bar_new ("top", "horizontal", "0",
                                   "test_bw_item1,test_bw_item2");
    CHECK(bar);
    bar_window = gui_bar_window_search_bar (gui_current_window, bar);
    CHECK(bar_window);
    WEE_CHECK_FILLING("");
    test_gui_bar_window_set_content (0, "abc");
    WEE_CHECK_FILLING("abc");
    test_gui_bar_window_set_content (1, "de\nfg");
    WEE_CHECK_FILLING("abc de fg");
    LONGS_EQUAL(0, num_spacers);
    test_gui_bar_window_set_content (1, "x\ry");
    WEE_CHECK_FILLING("abc x\ny");
    gui_bar_free (bar);

    /* Horizontal filling with spacers. */
    bar = test_gui_bar_window_bar_new ("top", "horizontal", "1",
                                   "spacer,test_bw_item1,spacer,test_bw_item2");
    CHECK(bar);
    bar_window = gui_bar_window_search_bar (gui_current_window, bar);
    test_gui_bar_window_set_content (1, "def");
    WEE_CHECK_FILLING("abc def");
    LONGS_EQUAL(2, num_spacers);
    gui_bar_free (bar);

    /* Vertical filling: items separated by a new line. */
    bar = test_gui_bar_window_bar_new ("top", "vertical", "0",
                                   "test_bw_item1,test_bw_item2");
    CHECK(bar);
    bar_window = gui_bar_window_search_bar (gui_current_window, bar);
    test_gui_bar_window_set_content (1, "de\nfg");
    WEE_CHECK_FILLING("abc\nde\nfg");
    test_gui_bar_window_set_content (0, NULL);
    test_gui_bar_window_set_content (1, NULL);
    POINTERS_EQUAL(NULL,
                   gui_bar_window_content_get_with_filling (bar_window,
                                                            gui_current_window,
                                                            &num_spacers));
    gui_bar_free (bar);

    /* Columns: 3 lines of 30 chars, 2 columns of 31 chars on 2 lines. */
    snprintf (content, sizeof (content), "%030d\n%030d\n%030d", 1, 2, 3);
    test_gui_bar_window_set_content (0, content);

    bar = test_gui_bar_window_bar_new ("top", "columns_horizontal", "0",
                                   "test_bw_item1,test_bw_item2");
    CHECK(bar);
    bar_window = gui_bar_window_search_bar (gui_current_window, bar);
    snprintf (expected, sizeof (expected), "%030d %030d\n%030d %30s\n",
              1, 2, 3, "");
    WEE_CHECK_FILLING(expected);
    LONGS_EQUAL(31, bar_window->screen_col_size);
    LONGS_EQUAL(2, bar_window->screen_lines);
    gui_bar_free (bar);

    bar = test_gui_bar_window_bar_new ("top", "columns_vertical", "0",
                                   "test_bw_item1,test_bw_item2");
    CHECK(bar);
    bar_window = gui_bar_window_search_bar (gui_current_window, bar);
    snprintf (expected, sizeof (expected), "%030d %030d\n%030d %30s\n",
              1, 3, 2, "");
    WEE_CHECK_FILLING(expected);
    gui_bar_free (bar);

    /* Columns in a bar on the left: as many lines as bar height. */
    bar = test_gui_bar_window_bar_new ("left", "columns_vertical", "0",
                                   "test_bw_item1,test_bw_item2");
    CHECK(bar);
    bar_window = gui_bar_window_search_bar (gui_current_window, bar);
    test_gui_bar_window_set_content (0, "a\nb\nc");
    str = gui_bar_window_content_get_with_filling (bar_window,
                                                   gui_current_window,
                                                   &num_spacers);
    CHECK(str);
    free (str);
    LONGS_EQUAL(2, bar_window->screen_col_size);
    LONGS_EQUAL(bar_window->height, bar_window->screen_lines);
    gui_bar_free (bar);

    test_gui_bar_window_items_free ();
}

/*
 * Test functions:
 *   gui_bar_window_can_use_spacer
 */

TEST(GuiBarWindow, CanUseSpacer)
{
    struct t_gui_bar *bar;
    struct t_gui_bar_window *bar_window;

    bar = gui_bar_search ("title");
    CHECK(bar);
    bar_window = gui_bar_window_search_bar (gui_windows, bar);
    CHECK(bar_window);
    LONGS_EQUAL(1, gui_bar_window_can_use_spacer (bar_window));

    bar = gui_bar_search ("status");
    CHECK(bar);
    bar_window = gui_bar_window_search_bar (gui_windows, bar);
    CHECK(bar_window);
    LONGS_EQUAL(1, gui_bar_window_can_use_spacer (bar_window));

    bar = gui_bar_search ("input");
    CHECK(bar);
    bar_window = gui_bar_window_search_bar (gui_windows, bar);
    CHECK(bar_window);
    LONGS_EQUAL(0, gui_bar_window_can_use_spacer (bar_window));
}

/*
 * Test functions:
 *   gui_bar_window_compute_spacers_size
 */

TEST(GuiBarWindow, ComputeSpacersSize)
{
    int *spacers;

    POINTERS_EQUAL(NULL, gui_bar_window_compute_spacers_size (-1, 0, 0));
    POINTERS_EQUAL(NULL, gui_bar_window_compute_spacers_size (10, 0, 0));
    POINTERS_EQUAL(NULL, gui_bar_window_compute_spacers_size (10, 20, 0));
    POINTERS_EQUAL(NULL, gui_bar_window_compute_spacers_size (10, 20, 0));

    /* Length on screen == bar window width */
    POINTERS_EQUAL(NULL, gui_bar_window_compute_spacers_size (20, 20, 3));

    /* Length on screen > bar window width */
    POINTERS_EQUAL(NULL, gui_bar_window_compute_spacers_size (25, 20, 3));

    /* Single spacer */
    spacers = gui_bar_window_compute_spacers_size (10, 20, 1);
    CHECK(spacers);
    LONGS_EQUAL(10, spacers[0]);
    free (spacers);

    /* 2 spacers */
    spacers = gui_bar_window_compute_spacers_size (10, 20, 2);
    CHECK(spacers);
    LONGS_EQUAL(5, spacers[0]);
    LONGS_EQUAL(5, spacers[1]);
    free (spacers);

    /* 3 spacers */
    spacers = gui_bar_window_compute_spacers_size (10, 20, 3);
    CHECK(spacers);
    LONGS_EQUAL(4, spacers[0]);
    LONGS_EQUAL(3, spacers[1]);
    LONGS_EQUAL(3, spacers[2]);
    free (spacers);

    /* 4 spacers */
    spacers = gui_bar_window_compute_spacers_size (10, 20, 4);
    CHECK(spacers);
    LONGS_EQUAL(3, spacers[0]);
    LONGS_EQUAL(3, spacers[1]);
    LONGS_EQUAL(2, spacers[2]);
    LONGS_EQUAL(2, spacers[3]);
    free (spacers);

    /* 12 spacers */
    spacers = gui_bar_window_compute_spacers_size (10, 20, 12);
    CHECK(spacers);
    LONGS_EQUAL(1, spacers[0]);
    LONGS_EQUAL(1, spacers[1]);
    LONGS_EQUAL(1, spacers[2]);
    LONGS_EQUAL(1, spacers[3]);
    LONGS_EQUAL(1, spacers[4]);
    LONGS_EQUAL(1, spacers[5]);
    LONGS_EQUAL(1, spacers[6]);
    LONGS_EQUAL(1, spacers[7]);
    LONGS_EQUAL(1, spacers[8]);
    LONGS_EQUAL(1, spacers[9]);
    LONGS_EQUAL(0, spacers[10]);
    LONGS_EQUAL(0, spacers[11]);
    free (spacers);
}

/*
 * Test functions:
 *   gui_bar_window_coords_add
 */

TEST(GuiBarWindow, CoordsAdd)
{
    struct t_gui_bar *bar;
    struct t_gui_bar_window *bar_window;

    gui_bar_window_coords_add (NULL, 0, 0, 0, 0, 0);

    bar = test_gui_bar_window_bar_new ("top", "horizontal", "1", "time");
    CHECK(bar);
    bar_window = gui_bar_window_search_bar (gui_current_window, bar);
    CHECK(bar_window);
    gui_bar_window_coords_free (bar_window);
    LONGS_EQUAL(0, bar_window->coords_count);
    POINTERS_EQUAL(NULL, bar_window->coords);

    gui_bar_window_coords_add (bar_window, 1, 2, 3, 4, 5);
    LONGS_EQUAL(1, bar_window->coords_count);
    gui_bar_window_coords_add (bar_window, 6, 7, 8, 9, 10);
    LONGS_EQUAL(2, bar_window->coords_count);
    LONGS_EQUAL(1, bar_window->coords[0]->item);
    LONGS_EQUAL(2, bar_window->coords[0]->subitem);
    LONGS_EQUAL(3, bar_window->coords[0]->line);
    LONGS_EQUAL(4, bar_window->coords[0]->x);
    LONGS_EQUAL(5, bar_window->coords[0]->y);
    LONGS_EQUAL(6, bar_window->coords[1]->item);
    LONGS_EQUAL(10, bar_window->coords[1]->y);

    gui_bar_free (bar);
}

/*
 * Test functions:
 *   gui_bar_window_coords_free
 */

TEST(GuiBarWindow, CoordsFree)
{
    struct t_gui_bar *bar;
    struct t_gui_bar_window *bar_window;

    gui_bar_window_coords_free (NULL);

    bar = test_gui_bar_window_bar_new ("top", "horizontal", "1", "time");
    CHECK(bar);
    bar_window = gui_bar_window_search_bar (gui_current_window, bar);
    CHECK(bar_window);
    gui_bar_window_coords_add (bar_window, 1, 2, 3, 4, 5);
    gui_bar_window_coords_add (bar_window, 6, 7, 8, 9, 10);
    gui_bar_window_coords_free (bar_window);
    LONGS_EQUAL(0, bar_window->coords_count);
    POINTERS_EQUAL(NULL, bar_window->coords);

    gui_bar_free (bar);
}

/*
 * Test functions:
 *   gui_bar_window_insert
 */

TEST(GuiBarWindow, Insert)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_bar_window_new
 */

TEST(GuiBarWindow, New)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_bar_window_get_current_size
 */

TEST(GuiBarWindow, GetCurrentSize)
{
    struct t_gui_bar *bar;
    struct t_gui_bar_window *bar_window;

    bar = test_gui_bar_window_bar_new ("top", "horizontal", "2", "time");
    CHECK(bar);
    bar_window = gui_bar_window_search_bar (gui_current_window, bar);
    CHECK(bar_window);
    LONGS_EQUAL(2, gui_bar_window_get_current_size (bar_window));
    gui_bar_free (bar);
}

/*
 * Test functions:
 *   gui_bar_window_get_max_size_in_window
 */

TEST(GuiBarWindow, GetMaxSizeInWindow)
{
    struct t_gui_bar *bar;
    struct t_gui_bar_window *bar_window;

    LONGS_EQUAL(1, gui_bar_window_get_max_size_in_window (NULL, NULL));

    bar = test_gui_bar_window_bar_new ("top", "horizontal", "2", "time");
    CHECK(bar);
    bar_window = gui_bar_window_search_bar (gui_current_window, bar);
    CHECK(bar_window);
    LONGS_EQUAL(gui_current_window->win_chat_height + 1,
                gui_bar_window_get_max_size_in_window (bar_window,
                                                       gui_current_window));
    gui_bar_free (bar);

    bar = test_gui_bar_window_bar_new ("left", "vertical", "5", "time");
    CHECK(bar);
    bar_window = gui_bar_window_search_bar (gui_current_window, bar);
    CHECK(bar_window);
    LONGS_EQUAL(gui_current_window->win_chat_width + 4,
                gui_bar_window_get_max_size_in_window (bar_window,
                                                       gui_current_window));
    gui_bar_free (bar);
}

/*
 * Test functions:
 *   gui_bar_window_get_max_size
 */

TEST(GuiBarWindow, GetMaxSize)
{
    struct t_gui_bar *bar;
    struct t_gui_bar_window *bar_window;

    bar = test_gui_bar_window_bar_new ("top", "horizontal", "2", "time");
    CHECK(bar);
    bar_window = gui_bar_window_search_bar (gui_current_window, bar);
    CHECK(bar_window);

    /* In a window. */
    LONGS_EQUAL(gui_current_window->win_chat_height + 1,
                gui_bar_window_get_max_size (bar_window, gui_current_window));

    /* In all windows: the smallest one. */
    LONGS_EQUAL(gui_current_window->win_chat_height + 1,
                gui_bar_window_get_max_size (bar_window, NULL));

    gui_bar_free (bar);
}

/*
 * Test functions:
 *   gui_bar_window_set_current_size
 */

TEST(GuiBarWindow, SetCurrentSize)
{
    struct t_gui_bar *bar;
    struct t_gui_bar_window *bar_window;
    int max_size;

    gui_bar_window_set_current_size (NULL, NULL, 2);

    bar = test_gui_bar_window_bar_new ("top", "horizontal", "0", "time");
    CHECK(bar);
    bar_window = gui_bar_window_search_bar (gui_current_window, bar);
    CHECK(bar_window);
    LONGS_EQUAL(1, bar_window->current_size);

    gui_bar_window_set_current_size (bar_window, gui_current_window, 3);
    LONGS_EQUAL(3, bar_window->current_size);
    LONGS_EQUAL(3, bar_window->height);

    /* Size 0 means 1. */
    gui_bar_window_set_current_size (bar_window, gui_current_window, 0);
    LONGS_EQUAL(1, bar_window->current_size);

    /* Limited by option "size_max". */
    config_file_option_set (bar->options[GUI_BAR_OPTION_SIZE_MAX], "2", 1);
    gui_bar_window_set_current_size (bar_window, gui_current_window, 5);
    LONGS_EQUAL(2, bar_window->current_size);
    config_file_option_set (bar->options[GUI_BAR_OPTION_SIZE_MAX], "0", 1);

    /* Limited by the window size. */
    max_size = gui_bar_window_get_max_size (bar_window, gui_current_window);
    gui_bar_window_set_current_size (bar_window, gui_current_window, 1000);
    LONGS_EQUAL(max_size, bar_window->current_size);

    gui_bar_free (bar);
}

/*
 * Test functions:
 *   gui_bar_window_free
 */

TEST(GuiBarWindow, Free)
{
    /* Test free of NULL bar window. */
    gui_bar_window_free (NULL, gui_current_window);
    gui_bar_window_free (NULL, NULL);
}

/*
 * Test functions:
 *   gui_bar_window_remove_unused_bars
 */

TEST(GuiBarWindow, RemoveUnusedBars)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_bar_window_add_missing_bars
 */

TEST(GuiBarWindow, AddMissingBars)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_bar_window_scroll
 */

TEST(GuiBarWindow, Scroll)
{
    struct t_gui_bar *bar;
    struct t_gui_bar_window *bar_window;
    char content[256];

    gui_bar_window_scroll (NULL, NULL, 0, 0, 0, 1, 0, 1);

    test_gui_bar_window_items_new ();

    /* Vertical scroll: 10 lines in a bar of 2 lines. */
    test_gui_bar_window_set_content (0, "1\n2\n3\n4\n5\n6\n7\n8\n9\n10");
    bar = test_gui_bar_window_bar_new ("top", "vertical", "2", "test_bw_item1");
    CHECK(bar);
    bar_window = gui_bar_window_search_bar (gui_current_window, bar);
    CHECK(bar_window);
    gui_bar_window_draw (bar_window, gui_current_window);
    gui_bar_window_scroll (bar_window, gui_current_window, 0, 0, 0, 1, 0, 3);
    LONGS_EQUAL(3, bar_window->scroll_y);
    gui_bar_window_scroll (bar_window, gui_current_window, 0, 0, 0, 0, 0, 1);
    LONGS_EQUAL(2, bar_window->scroll_y);
    gui_bar_window_scroll (bar_window, gui_current_window, 0, 0, 0, 0, 0, 10);
    LONGS_EQUAL(0, bar_window->scroll_y);
    gui_bar_window_scroll (bar_window, gui_current_window, 0, 0, 1, 0, 0, 0);
    LONGS_EQUAL(8, bar_window->scroll_y);
    gui_bar_window_scroll (bar_window, gui_current_window, 0, 1, 0, 0, 0, 0);
    LONGS_EQUAL(0, bar_window->scroll_y);
    gui_bar_window_scroll (bar_window, gui_current_window, 0, 0, 0, 1, 1, 50);
    LONGS_EQUAL(1, bar_window->scroll_y);
    gui_bar_window_scroll (bar_window, gui_current_window, 0, 0, 0, 1, 1, 10);
    LONGS_EQUAL(2, bar_window->scroll_y);
    LONGS_EQUAL(0, bar_window->scroll_x);
    gui_bar_free (bar);

    /* Horizontal scroll: 200 chars in a bar of one line. */
    memset (content, 'a', 200);
    content[200] = '\0';
    test_gui_bar_window_set_content (0, content);
    bar = test_gui_bar_window_bar_new ("top", "horizontal", "1", "test_bw_item1");
    CHECK(bar);
    bar_window = gui_bar_window_search_bar (gui_current_window, bar);
    CHECK(bar_window);
    gui_bar_window_draw (bar_window, gui_current_window);
    gui_bar_window_scroll (bar_window, gui_current_window, 1, 0, 0, 1, 0, 10);
    LONGS_EQUAL(10, bar_window->scroll_x);
    gui_bar_window_scroll (bar_window, gui_current_window, 1, 0, 1, 0, 0, 0);
    LONGS_EQUAL(200 - bar_window->width, bar_window->scroll_x);
    gui_bar_window_scroll (bar_window, gui_current_window, 1, 0, 0, 0, 1, 50);
    LONGS_EQUAL(200 - bar_window->width - (bar_window->width / 2),
                bar_window->scroll_x);
    gui_bar_window_scroll (bar_window, gui_current_window, 1, 1, 0, 0, 0, 0);
    LONGS_EQUAL(0, bar_window->scroll_x);
    LONGS_EQUAL(0, bar_window->scroll_y);
    gui_bar_free (bar);

    test_gui_bar_window_items_free ();
}

/*
 * Test functions:
 *   gui_bar_window_update_cb
 */

TEST(GuiBarWindow, UpdateCb)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_bar_window_hdata_bar_window_cb
 */

TEST(GuiBarWindow, HdataBarWindowCb)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_bar_window_add_to_infolist
 */

TEST(GuiBarWindow, AddToInfolist)
{
    struct t_gui_bar *bar;
    struct t_gui_bar_window *bar_window;
    struct t_infolist *infolist;

    LONGS_EQUAL(0, gui_bar_window_add_to_infolist (NULL, NULL));

    test_gui_bar_window_items_new ();
    test_gui_bar_window_set_content (0, "abc\ndef");

    bar = test_gui_bar_window_bar_new ("top", "horizontal", "3",
                                       "test_bw_item1,test_bw_item2");
    CHECK(bar);
    bar_window = gui_bar_window_search_bar (gui_current_window, bar);
    CHECK(bar_window);
    gui_bar_window_draw (bar_window, gui_current_window);

    infolist = infolist_new (NULL);
    CHECK(infolist);
    LONGS_EQUAL(0, gui_bar_window_add_to_infolist (infolist, NULL));
    LONGS_EQUAL(1, gui_bar_window_add_to_infolist (infolist, bar_window));
    CHECK(infolist_next (infolist));
    POINTERS_EQUAL(bar, infolist_pointer (infolist, "bar"));
    LONGS_EQUAL(bar_window->x, infolist_integer (infolist, "x"));
    LONGS_EQUAL(bar_window->y, infolist_integer (infolist, "y"));
    LONGS_EQUAL(bar_window->width, infolist_integer (infolist, "width"));
    LONGS_EQUAL(3, infolist_integer (infolist, "height"));
    LONGS_EQUAL(0, infolist_integer (infolist, "scroll_x"));
    LONGS_EQUAL(0, infolist_integer (infolist, "scroll_y"));
    LONGS_EQUAL(-1, infolist_integer (infolist, "cursor_x"));
    LONGS_EQUAL(-1, infolist_integer (infolist, "cursor_y"));
    LONGS_EQUAL(3, infolist_integer (infolist, "current_size"));
    LONGS_EQUAL(2, infolist_integer (infolist, "items_count"));
    STRCMP_EQUAL("abc\ndef",
                 infolist_string (infolist, "items_content_00001_00001"));
    LONGS_EQUAL(2,
                infolist_integer (infolist, "items_num_lines_00001_00001"));
    POINTERS_EQUAL(NULL,
                   infolist_string (infolist, "items_content_00002_00001"));
    LONGS_EQUAL(0,
                infolist_integer (infolist, "items_num_lines_00002_00001"));
    POINTERS_EQUAL(bar_window->gui_objects,
                   infolist_pointer (infolist, "gui_objects"));
    POINTERS_EQUAL(NULL, infolist_next (infolist));
    infolist_free (infolist);

    gui_bar_free (bar);
    test_gui_bar_window_items_free ();
}

/*
 * Test functions:
 *   gui_bar_window_print_log
 */

TEST(GuiBarWindow, PrintLog)
{
    /* TODO: write tests */
}
