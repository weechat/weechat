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
#include "src/core/core-utf8.h"
#include "src/gui/gui-bar.h"
#include "src/gui/gui-bar-item.h"
#include "src/gui/gui-bar-window.h"
#include "src/gui/gui-chat.h"
#include "src/gui/gui-color.h"
#include "src/gui/gui-window.h"
#include "src/gui/curses/gui-curses.h"
#include "src/gui/curses/gui-curses-window.h"

extern int gui_window_user_style_depth;
extern int gui_bar_window_print_string (struct t_gui_bar_window *bar_window,
                                        struct t_gui_window *window,
                                        enum t_gui_bar_filling filling,
                                        int *x, int *y,
                                        const char *string,
                                        int reset_color_before_display,
                                        int hide_chars_if_scrolling,
                                        int *index_item, int *index_subitem,
                                        int *index_line);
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

TEST(GuiCursesBarWindow, DrawBarMarkersInContent)
{
    char content[256], str_start_item[16], str_start_line_item[16];
    int i, x, y, index_item, index_subitem, index_line;

    snprintf (str_start_item, sizeof (str_start_item), "%c%c%c",
              GUI_COLOR_COLOR_CHAR, GUI_COLOR_BAR_CHAR,
              GUI_COLOR_BAR_START_ITEM);
    snprintf (str_start_line_item, sizeof (str_start_line_item), "%c%c%c",
              GUI_COLOR_COLOR_CHAR, GUI_COLOR_BAR_CHAR,
              GUI_COLOR_BAR_START_LINE_ITEM);

    create_bar ("top", "horizontal", "1", "test_item,test_item");
    CHECK(bar_window);

    /*
     * Markers in item content are removed: each item starts at the
     * expected position.
     */
    snprintf (content, sizeof (content), "a%s%sb%sc",
              str_start_item, str_start_item, str_start_line_item);
    set_content (content);
    gui_bar_window_draw (bar_window, gui_current_window);
    LONGS_EQUAL(3, bar_window->coords_count);
    LONGS_EQUAL(0, bar_window->coords[0]->item);
    LONGS_EQUAL(0, bar_window->coords[0]->subitem);
    LONGS_EQUAL(0, bar_window->coords[0]->x);
    LONGS_EQUAL(1, bar_window->coords[1]->item);
    LONGS_EQUAL(0, bar_window->coords[1]->subitem);
    LONGS_EQUAL(4, bar_window->coords[1]->x);
    LONGS_EQUAL(-1, bar_window->coords[2]->item);
    LONGS_EQUAL(-1, bar_window->coords[2]->subitem);

    /*
     * Extra markers in string displayed: indexes of items must stay in bar
     * items (an out-of-bounds read of items_subcount is detected only with
     * valgrind or a sanitizer).
     */
    gui_bar_window_coords_free (bar_window);
    snprintf (content, sizeof (content), "%sa%s%s%s%s%sb%sc%s",
              str_start_item, str_start_item, str_start_item, str_start_item,
              str_start_item, str_start_item, str_start_line_item,
              str_start_item);
    x = 0;
    y = 0;
    index_item = -1;
    index_subitem = -1;
    index_line = 0;
    gui_bar_window_print_string (bar_window, gui_current_window,
                                 GUI_BAR_FILLING_HORIZONTAL,
                                 &x, &y, content, 0, 0,
                                 &index_item, &index_subitem, &index_line);
    CHECK(bar_window->coords_count > 3);
    LONGS_EQUAL(0, bar_window->coords[0]->item);
    LONGS_EQUAL(1, bar_window->coords[1]->item);
    for (i = 2; i < bar_window->coords_count; i++)
    {
        LONGS_EQUAL(-1, bar_window->coords[i]->item);
        LONGS_EQUAL(-1, bar_window->coords[i]->subitem);
    }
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

/*
 * Test functions:
 *   gui_bar_window_print_string
 */

#define WEE_PRINT(__string, __reset, __hide)                            \
    rc = gui_bar_window_print_string (bar_window, gui_current_window,   \
                                      GUI_BAR_FILLING_HORIZONTAL,       \
                                      &x, &y, __string, __reset,        \
                                      __hide, &index_item,              \
                                      &index_subitem, &index_line);

TEST(GuiCursesBarWindow, PrintString)
{
    char string[1024];
    int rc, x, y, index_item, index_subitem, index_line, length_tab;

    create_bar ("top", "horizontal", "2", "test_item");
    CHECK(bar_window);
    set_content ("test");
    gui_bar_window_draw (bar_window, gui_current_window);
    LONGS_EQUAL(80, bar_window->width);
    LONGS_EQUAL(2, bar_window->height);

    x = 0;
    y = 0;
    index_item = -1;
    index_subitem = -1;
    index_line = 0;

    /* Invalid arguments or empty string: nothing displayed. */
    LONGS_EQUAL(1, gui_bar_window_print_string (
                    NULL, gui_current_window, GUI_BAR_FILLING_HORIZONTAL,
                    &x, &y, "abc", 0, 0,
                    &index_item, &index_subitem, &index_line));
    WEE_PRINT(NULL, 0, 0);
    LONGS_EQUAL(1, rc);
    WEE_PRINT("", 0, 0);
    LONGS_EQUAL(1, rc);
    LONGS_EQUAL(0, x);
    LONGS_EQUAL(0, y);

    /* Text, with reset of color before display. */
    WEE_PRINT("abc", 1, 0);
    LONGS_EQUAL(1, rc);
    LONGS_EQUAL(3, x);

    /*
     * Color codes take no space on screen: fg, bg, fg+bg, pair, WeeChat
     * color, bar colors, unknown bar code (char after it is displayed),
     * reset color, set/remove attribute and reset.
     */
    x = 0;
    snprintf (string, sizeof (string),
              "%s%s%s%c%c00005%c01%c%cF%c%cD%c%cB%c%cs%c%c"
              "%c%c%c%c%c%c%cab%c%czc",
              gui_color_get_custom ("red"),
              gui_color_get_custom (",blue"),
              gui_color_get_custom ("yellow,green"),
              GUI_COLOR_COLOR_CHAR, GUI_COLOR_EXTENDED_CHAR,
              GUI_COLOR_COLOR_CHAR,
              GUI_COLOR_COLOR_CHAR, GUI_COLOR_BAR_CHAR,
              GUI_COLOR_COLOR_CHAR, GUI_COLOR_BAR_CHAR,
              GUI_COLOR_COLOR_CHAR, GUI_COLOR_BAR_CHAR,
              GUI_COLOR_COLOR_CHAR, GUI_COLOR_BAR_CHAR,
              GUI_COLOR_COLOR_CHAR, GUI_COLOR_RESET_CHAR,
              GUI_COLOR_SET_ATTR_CHAR, GUI_COLOR_ATTR_BOLD_CHAR,
              GUI_COLOR_REMOVE_ATTR_CHAR, GUI_COLOR_ATTR_BOLD_CHAR,
              GUI_COLOR_SET_ATTR_CHAR, GUI_COLOR_ATTR_UNDERLINE_CHAR,
              GUI_COLOR_RESET_CHAR,
              GUI_COLOR_COLOR_CHAR, GUI_COLOR_BAR_CHAR);
    WEE_PRINT(string, 0, 0);
    LONGS_EQUAL(1, rc);
    LONGS_EQUAL(4, x);

    /* Emphasis enabled, then disabled. */
    x = 0;
    gui_window_current_emphasis = 0;
    snprintf (string, sizeof (string), "%c%cab",
              GUI_COLOR_COLOR_CHAR, GUI_COLOR_EMPHASIS_CHAR);
    WEE_PRINT(string, 0, 0);
    LONGS_EQUAL(1, gui_window_current_emphasis);
    LONGS_EQUAL(2, x);
    snprintf (string, sizeof (string), "%c%c",
              GUI_COLOR_COLOR_CHAR, GUI_COLOR_EMPHASIS_CHAR);
    WEE_PRINT(string, 0, 0);
    LONGS_EQUAL(0, gui_window_current_emphasis);

    /* Save and restore style. */
    gui_window_user_style_reset ();
    snprintf (string, sizeof (string), "%c%c",
              GUI_COLOR_COLOR_CHAR, GUI_COLOR_SAVE_CHAR);
    WEE_PRINT(string, 0, 0);
    LONGS_EQUAL(1, gui_window_user_style_depth);
    snprintf (string, sizeof (string), "%c%c",
              GUI_COLOR_COLOR_CHAR, GUI_COLOR_RESTORE_CHAR);
    WEE_PRINT(string, 0, 0);
    LONGS_EQUAL(0, gui_window_user_style_depth);

    /* Control char displayed as a letter (with or without reverse). */
    x = 0;
    WEE_PRINT("a\x01" "b", 0, 0);
    LONGS_EQUAL(3, x);
    snprintf (string, sizeof (string), "%c%c\x02",
              GUI_COLOR_SET_ATTR_CHAR, GUI_COLOR_ATTR_REVERSE_CHAR);
    WEE_PRINT(string, 0, 0);
    CHECK(gui_window_current_color_attr & A_REVERSE);
    LONGS_EQUAL(4, x);
    snprintf (string, sizeof (string), "%c", GUI_COLOR_RESET_CHAR);
    WEE_PRINT(string, 0, 0);
    LONGS_EQUAL(0, gui_window_current_color_attr);

    /* Tabulation expanded, UTF-8 chars (wide char on 2 columns). */
    length_tab = strlen (config_tab_spaces);
    x = 0;
    WEE_PRINT("a\tb", 0, 0);
    LONGS_EQUAL(2 + length_tab, x);
    x = 0;
    WEE_PRINT("é日", 0, 0);
    LONGS_EQUAL(3, x);

    /* Whitespace mode: spaces and tabulations replaced. */
    gui_chat_whitespace_mode = 1;
    x = 0;
    WEE_PRINT("a b\tc", 0, 0);
    LONGS_EQUAL(4 + utf8_strlen_screen (config_tab_spaces_whitespace), x);
    gui_chat_whitespace_mode = 0;

    /* Hidden input: chars not displayed. */
    x = 0;
    snprintf (string, sizeof (string), "%c%c%chidden%c%c%cab",
              GUI_COLOR_COLOR_CHAR, GUI_COLOR_BAR_CHAR,
              GUI_COLOR_BAR_START_INPUT_HIDDEN_CHAR,
              GUI_COLOR_COLOR_CHAR, GUI_COLOR_BAR_CHAR,
              GUI_COLOR_BAR_START_INPUT_CHAR);
    WEE_PRINT(string, 0, 0);
    LONGS_EQUAL(2, x);

    /* Chars hidden by horizontal scroll. */
    bar_window->scroll_x = 2;
    x = 0;
    WEE_PRINT("abcd", 0, 1);
    LONGS_EQUAL(2, x);
    x = 0;
    WEE_PRINT("abcd", 0, 0);
    LONGS_EQUAL(4, x);
    bar_window->scroll_x = 0;

    /* Text wrapped on second line, then not enough space. */
    memset (string, 'a', 50);
    string[50] = '\0';
    x = 75;
    y = 0;
    WEE_PRINT(string, 0, 0);
    LONGS_EQUAL(1, rc);
    LONGS_EQUAL(1, y);
    LONGS_EQUAL(45, x);
    WEE_PRINT(string, 0, 0);
    LONGS_EQUAL(0, rc);
    LONGS_EQUAL(1, y);
    LONGS_EQUAL(80, x);

    /* Vertical filling: text truncated at end of line. */
    x = 75;
    y = 0;
    rc = gui_bar_window_print_string (bar_window, gui_current_window,
                                      GUI_BAR_FILLING_VERTICAL,
                                      &x, &y, string, 0, 0,
                                      &index_item, &index_subitem,
                                      &index_line);
    LONGS_EQUAL(1, rc);
    LONGS_EQUAL(0, y);
    LONGS_EQUAL(80, x);

    /* Inactive window (background color for inactive window). */
    x = 0;
    y = 0;
    rc = gui_bar_window_print_string (bar_window, NULL,
                                      GUI_BAR_FILLING_HORIZONTAL,
                                      &x, &y, "ab", 1, 0,
                                      &index_item, &index_subitem,
                                      &index_line);
    LONGS_EQUAL(1, rc);
    LONGS_EQUAL(2, x);
}
