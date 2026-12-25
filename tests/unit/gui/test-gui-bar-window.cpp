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

/* Test bar window functions */

#include "CppUTest/TestHarness.h"

extern "C"
{
#include <stdio.h>
#include <string.h>
#include "src/core/core-hook.h"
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
}

/* actions done by the callback of the test bar item "test_bw_action" */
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
            /* merge the other window: "window" is closed */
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

        /* free test bar and item (if a test failed before freeing them) */
        ptr_bar = gui_bar_search ("test_bw");
        if (ptr_bar)
            gui_bar_free (ptr_bar);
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
    LONGS_EQUAL(0, gui_bar_window_valid (NULL));
    LONGS_EQUAL(0, gui_bar_window_valid ((struct t_gui_bar_window *)0x1));

    LONGS_EQUAL(1, gui_bar_window_valid (gui_windows->bar_windows));

    LONGS_EQUAL(0, gui_bar_window_valid (gui_windows->bar_windows + 1));
}

/*
 * Test functions:
 *   gui_bar_window_search_bar
 */

TEST(GuiBarWindow, SearchBar)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_bar_window_coords_item_valid
 */

TEST(GuiBarWindow, CoordsItemValid)
{
    struct t_gui_bar bar;
    struct t_gui_bar_window bar_window;
    int items_subcount[2] = { 1, 2 };

    /* bar with 2 items: first with 1 sub-item, second with 2 sub-items */
    memset (&bar, 0, sizeof (bar));
    memset (&bar_window, 0, sizeof (bar_window));
    bar.items_count = 2;
    bar.items_subcount = items_subcount;
    bar_window.bar = &bar;

    LONGS_EQUAL(0, gui_bar_window_coords_item_valid (&bar_window, -1, -1));
    LONGS_EQUAL(0, gui_bar_window_coords_item_valid (&bar_window, -1, 0));
    LONGS_EQUAL(0, gui_bar_window_coords_item_valid (&bar_window, 0, -1));
    LONGS_EQUAL(0, gui_bar_window_coords_item_valid (&bar_window, 0, 1));
    LONGS_EQUAL(0, gui_bar_window_coords_item_valid (&bar_window, 1, 2));
    LONGS_EQUAL(0, gui_bar_window_coords_item_valid (&bar_window, 2, 0));
    LONGS_EQUAL(0, gui_bar_window_coords_item_valid (&bar_window, 100, 0));

    LONGS_EQUAL(1, gui_bar_window_coords_item_valid (&bar_window, 0, 0));
    LONGS_EQUAL(1, gui_bar_window_coords_item_valid (&bar_window, 1, 0));
    LONGS_EQUAL(1, gui_bar_window_coords_item_valid (&bar_window, 1, 1));
}

/*
 * Test functions:
 *   gui_bar_window_search_by_xy
 */

TEST(GuiBarWindow, SearchByXy)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_bar_window_get_size
 */

TEST(GuiBarWindow, GetSize)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_bar_window_calculate_pos_size
 */

TEST(GuiBarWindow, CalculatePosSize)
{
    /* TODO: write tests */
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

    /* only markers */
    snprintf (string, sizeof (string), "%s%s%s",
              str_start_item, str_start_line_item, str_start_item);
    gui_bar_window_remove_item_markers (string);
    STRCMP_EQUAL("", string);

    /* markers removed, other color codes and bar codes kept */
    snprintf (string, sizeof (string), "%sa%sb%s%s%sc%s",
              str_start_item, str_start_line_item, gui_color_get_custom ("red"),
              str_spacer, str_start_item, str_start_line_item);
    snprintf (expected, sizeof (expected), "ab%s%sc",
              gui_color_get_custom ("red"), str_spacer);
    gui_bar_window_remove_item_markers (string);
    STRCMP_EQUAL(expected, string);

    /* markers created by the removal of other markers: removed */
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

    /* incomplete marker at the end of string: kept */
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

char *test_gui_bar_window_content[2] = { NULL, NULL };

struct t_gui_bar_item *test_gui_bar_window_items[2] = { NULL, NULL };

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

    /* no refresh needed: content is not changed */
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
             * action when switching to buffer, drawing the bar, setting items
             * or scrolling the bar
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
                /* the content of bar is the one of the buffer displayed */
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
    /* make C++ compiler happy */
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
    /* TODO: write tests */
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

    /* length on screen == bar window width */
    POINTERS_EQUAL(NULL, gui_bar_window_compute_spacers_size (20, 20, 3));

    /* length on screen > bar window width */
    POINTERS_EQUAL(NULL, gui_bar_window_compute_spacers_size (25, 20, 3));

    /* single spacer */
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
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_bar_window_coords_free
 */

TEST(GuiBarWindow, CoordsFree)
{
    /* TODO: write tests */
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
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_bar_window_get_max_size_in_window
 */

TEST(GuiBarWindow, GetMaxSizeInWindow)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_bar_window_get_max_size
 */

TEST(GuiBarWindow, GetMaxSize)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_bar_window_set_current_size
 */

TEST(GuiBarWindow, SetCurrentSize)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_bar_window_free
 */

TEST(GuiBarWindow, Free)
{
    /* test free of NULL bar window */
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
    /* TODO: write tests */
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
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_bar_window_print_log
 */

TEST(GuiBarWindow, PrintLog)
{
    /* TODO: write tests */
}
