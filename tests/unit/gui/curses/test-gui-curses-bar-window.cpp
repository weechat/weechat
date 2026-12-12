/*
 * SPDX-FileCopyrightText: 2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* Test bar window functions (Curses interface) */

#include "CppUTest/TestHarness.h"

extern "C"
{
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "src/core/weechat.h"
#include "src/core/core-config.h"
#include "src/core/core-config-file.h"
#include "src/gui/gui-bar.h"
#include "src/gui/gui-bar-item.h"
#include "src/gui/gui-bar-window.h"
#include "src/gui/gui-color.h"
#include "src/gui/gui-window.h"

extern char *gui_bar_window_expand_spacers (const char *string,
                                            int length_on_screen,
                                            int bar_window_width,
                                            int num_spacers);
}

char *test_bar_window_item_content = NULL;

/*
 * Build the content of the test bar item.
 */

char *
test_bar_window_item_cb (const void *pointer, void *data,
                         struct t_gui_bar_item *item,
                         struct t_gui_window *window,
                         struct t_gui_buffer *buffer,
                         struct t_hashtable *extra_info)
{
    (void) pointer;
    (void) data;
    (void) item;
    (void) window;
    (void) buffer;
    (void) extra_info;

    return (test_bar_window_item_content) ?
        strdup (test_bar_window_item_content) : NULL;
}

TEST_GROUP(GuiCursesBarWindow)
{
    struct t_gui_bar_item *item = NULL;
    struct t_gui_bar *bar = NULL;
    struct t_gui_bar_window *bar_window = NULL;

    void setup ()
    {
        test_bar_window_item_content = NULL;
        item = gui_bar_item_new (NULL, "test_item",
                                 &test_bar_window_item_cb, NULL, NULL);
    }

    void teardown ()
    {
        if (bar)
            gui_bar_free (bar);
        bar = NULL;
        bar_window = NULL;
        gui_bar_item_free (item);
        item = NULL;
        free (test_bar_window_item_content);
        test_bar_window_item_content = NULL;
    }

    void create_bar (const char *position, const char *filling,
                     const char *size, const char *items)
    {
        bar = gui_bar_new ("test_bar", "off", "0", "window", "", position,
                           filling, filling, size, "0",
                           "default", "default", "default", "default",
                           "off", items);
        bar_window = gui_bar_window_search_bar (gui_current_window, bar);
    }

    void set_content (const char *content)
    {
        free (test_bar_window_item_content);
        test_bar_window_item_content = (content) ? strdup (content) : NULL;
        gui_bar_item_update ("test_item");
    }
};

/*
 * Test functions:
 *   gui_bar_window_expand_spacers
 */

TEST(GuiCursesBarWindow, ExpandSpacers)
{
    char str_spacer[16], str_color[16], string[256], *str;

    snprintf (str_spacer, sizeof (str_spacer), "%c%c%c",
              GUI_COLOR_COLOR_CHAR, GUI_COLOR_BAR_CHAR, GUI_COLOR_BAR_SPACER);
    snprintf (str_color, sizeof (str_color), "%c%c%c",
              GUI_COLOR_COLOR_CHAR, GUI_COLOR_BAR_CHAR, GUI_COLOR_BAR_FG_CHAR);

    POINTERS_EQUAL(NULL, gui_bar_window_expand_spacers (NULL, 0, 10, 1));
    POINTERS_EQUAL(NULL, gui_bar_window_expand_spacers ("", 0, 10, 1));

    /* No spacer or not enough space: no expansion. */
    POINTERS_EQUAL(NULL, gui_bar_window_expand_spacers ("abc", 3, 10, 0));
    POINTERS_EQUAL(NULL, gui_bar_window_expand_spacers ("abc", 3, 3, 1));

    /* One spacer. */
    snprintf (string, sizeof (string), "ab%scd", str_spacer);
    str = gui_bar_window_expand_spacers (string, 4, 10, 1);
    STRCMP_EQUAL("ab      cd", str);
    free (str);

    /* Two spacers: the extra space goes to the first one. */
    snprintf (string, sizeof (string), "a%sb%sc", str_spacer, str_spacer);
    str = gui_bar_window_expand_spacers (string, 3, 10, 2);
    STRCMP_EQUAL("a    b   c", str);
    free (str);

    /* More spacers in string than expected: extra ones are removed. */
    snprintf (string, sizeof (string), "a%sb%sc", str_spacer, str_spacer);
    str = gui_bar_window_expand_spacers (string, 3, 10, 1);
    STRCMP_EQUAL("a       bc", str);
    free (str);

    /* Colors and UTF-8 chars are kept. */
    snprintf (string, sizeof (string), "%sé%s%cF01à",
              str_color, str_spacer, GUI_COLOR_COLOR_CHAR);
    str = gui_bar_window_expand_spacers (string, 2, 5, 1);
    snprintf (string, sizeof (string), "%sé   %cF01à",
              str_color, GUI_COLOR_COLOR_CHAR);
    STRCMP_EQUAL(string, str);
    free (str);
}

/*
 * Test functions:
 *   gui_bar_window_draw
 *   gui_bar_window_print_string
 */

TEST(GuiCursesBarWindow, DrawHorizontal)
{
    create_bar ("top", "horizontal", "0", "test_item");
    CHECK(bar_window);
    LONGS_EQUAL(0, bar_window->x);
    LONGS_EQUAL(1, bar_window->y);
    LONGS_EQUAL(80, bar_window->width);

    /* No content. */
    gui_bar_window_draw (bar_window, gui_current_window);
    LONGS_EQUAL(1, bar_window->current_size);
    LONGS_EQUAL(-1, bar_window->cursor_x);
    LONGS_EQUAL(-1, bar_window->cursor_y);

    /* Lines of item displayed on a single line. */
    set_content ("line1\nline2\nline3");
    gui_bar_window_draw (bar_window, gui_current_window);
    LONGS_EQUAL(1, bar_window->current_size);
    LONGS_EQUAL(4, bar_window->coords_count);
    LONGS_EQUAL(0, bar_window->coords[0]->item);
    LONGS_EQUAL(0, bar_window->coords[0]->line);
    LONGS_EQUAL(0, bar_window->coords[0]->x);
    LONGS_EQUAL(1, bar_window->coords[0]->y);
    LONGS_EQUAL(1, bar_window->coords[1]->line);
    LONGS_EQUAL(6, bar_window->coords[1]->x);
    LONGS_EQUAL(2, bar_window->coords[2]->line);
    LONGS_EQUAL(12, bar_window->coords[2]->x);
    LONGS_EQUAL(-1, bar_window->coords[3]->item);
    LONGS_EQUAL(17, bar_window->coords[3]->x);

    /* Scroll beyond end of content: scroll is reset. */
    bar_window->scroll_x = 50;
    gui_bar_window_draw (bar_window, gui_current_window);
    LONGS_EQUAL(0, bar_window->scroll_x);
}

TEST(GuiCursesBarWindow, DrawHorizontalLong)
{
    char content[256];

    memset (content, 'a', 200);
    content[200] = '\0';

    /* Bar with auto size: content displayed on 3 lines. */
    create_bar ("top", "horizontal", "0", "test_item");
    CHECK(bar_window);
    set_content (content);
    gui_bar_window_draw (bar_window, gui_current_window);
    LONGS_EQUAL(3, bar_window->current_size);

    /* Bar with size 1: content truncated, scroll is kept. */
    config_file_option_set (bar->options[GUI_BAR_OPTION_SIZE], "1", 1);
    bar_window = gui_bar_window_search_bar (gui_current_window, bar);
    gui_bar_window_draw (bar_window, gui_current_window);
    LONGS_EQUAL(1, bar_window->current_size);
    bar_window->scroll_x = 50;
    gui_bar_window_draw (bar_window, gui_current_window);
    LONGS_EQUAL(50, bar_window->scroll_x);
    bar_window->scroll_x = 150;
    gui_bar_window_draw (bar_window, gui_current_window);
    LONGS_EQUAL(120, bar_window->scroll_x);
}

TEST(GuiCursesBarWindow, DrawVertical)
{
    create_bar ("top", "vertical", "0", "test_item");
    CHECK(bar_window);

    /* One line per line of item. */
    set_content ("line1\nline2\nline3");
    gui_bar_window_draw (bar_window, gui_current_window);
    LONGS_EQUAL(3, bar_window->current_size);

    /* Fixed size: scroll limited to the hidden lines. */
    config_file_option_set (bar->options[GUI_BAR_OPTION_SIZE], "2", 1);
    bar_window = gui_bar_window_search_bar (gui_current_window, bar);
    gui_bar_window_draw (bar_window, gui_current_window);
    LONGS_EQUAL(2, bar_window->current_size);
    bar_window->scroll_y = 5;
    gui_bar_window_draw (bar_window, gui_current_window);
    LONGS_EQUAL(1, bar_window->scroll_y);
}

TEST(GuiCursesBarWindow, DrawLeft)
{
    create_bar ("left", "vertical", "0", "test_item");
    CHECK(bar_window);

    /* Width of bar is the longest line. */
    set_content ("a\nlonger line\nabc");
    gui_bar_window_draw (bar_window, gui_current_window);
    LONGS_EQUAL(11, bar_window->current_size);
}

TEST(GuiCursesBarWindow, DrawSpacer)
{
    create_bar ("top", "horizontal", "1", "test_item,spacer,test_item");
    CHECK(bar_window);
    set_content ("abc");
    gui_bar_window_draw (bar_window, gui_current_window);
    LONGS_EQUAL(1, bar_window->current_size);
    LONGS_EQUAL(0, bar_window->coords[0]->x);
    LONGS_EQUAL(77, bar_window->coords[bar_window->coords_count - 2]->x);
}

TEST(GuiCursesBarWindow, DrawInput)
{
    char content[512], str_start_input[16], str_cursor[16];
    int old_cursor_x, old_cursor_y;

    old_cursor_x = gui_window_cursor_x;
    old_cursor_y = gui_window_cursor_y;

    snprintf (str_start_input, sizeof (str_start_input), "%c%c%c",
              GUI_COLOR_COLOR_CHAR, GUI_COLOR_BAR_CHAR,
              GUI_COLOR_BAR_START_INPUT_CHAR);
    snprintf (str_cursor, sizeof (str_cursor), "%c%c%c",
              GUI_COLOR_COLOR_CHAR, GUI_COLOR_BAR_CHAR,
              GUI_COLOR_BAR_MOVE_CURSOR_CHAR);

    create_bar ("top", "horizontal", "1", "test_item");
    CHECK(bar_window);

    /*
     * Short input: cursor moved in bar (the fake ncurses does not track the
     * cursor position, so the column is always the start of bar).
     */
    snprintf (content, sizeof (content), "%sinput%s",
              str_start_input, str_cursor);
    set_content (content);
    gui_bar_window_draw (bar_window, gui_current_window);
    LONGS_EQUAL(0, bar_window->cursor_x);
    LONGS_EQUAL(1, bar_window->cursor_y);
    LONGS_EQUAL(0, gui_window_cursor_x);
    LONGS_EQUAL(1, gui_window_cursor_y);

    /* Long input: beginning of input hidden. */
    snprintf (content, sizeof (content),
              "prompt %s%0100d%s", str_start_input, 0, str_cursor);
    set_content (content);
    gui_bar_window_draw (bar_window, gui_current_window);
    LONGS_EQUAL(0, bar_window->cursor_x);
    LONGS_EQUAL(1, bar_window->cursor_y);

    /* Long input with scroll of 10 chars. */
    config_file_option_set (config_look_input_cursor_scroll, "10", 1);
    gui_bar_window_draw (bar_window, gui_current_window);
    LONGS_EQUAL(1, bar_window->cursor_y);
    config_file_option_reset (config_look_input_cursor_scroll, 1);

    gui_window_cursor_x = old_cursor_x;
    gui_window_cursor_y = old_cursor_y;
}
