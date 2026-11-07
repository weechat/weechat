/*
 * SPDX-FileCopyrightText: 2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* Test window functions (Curses interface) */

#include "CppUTest/TestHarness.h"

extern "C"
{
#include <stdio.h>
#include <unistd.h>
#include <string.h>
#include "src/gui/curses/headless/ncurses-fake.h"
#include "src/core/core-config.h"
#include "src/core/core-config-file.h"
#include "src/gui/gui-color.h"
#include "src/gui/curses/gui-curses-color.h"
#include "src/gui/curses/gui-curses-main.h"
#include "src/gui/curses/gui-curses-window.h"

extern struct t_gui_color *gui_weechat_colors;
extern struct t_gui_color gui_weechat_colors_bold[];
extern int gui_window_current_color_bold;
extern void gui_window_set_custom_color_fg (WINDOW *window, int fg);
extern int gui_window_current_style_fg;
extern int gui_window_current_style_bg;
extern int gui_window_user_style_depth;
extern int gui_color_term_colors;
extern void gui_window_string_apply_color_fg_bg (unsigned char **string,
                                                 WINDOW *window);
extern void gui_window_reset_style (WINDOW *window, int weechat_color);
extern void gui_window_reset_color (WINDOW *window, int weechat_color);
}

/*
 * Apply the fg+bg color code "__code" (the part after "^Y*") on stdscr and
 * check the current foreground and background colors.
 */

#define WEE_CHECK_APPLY_FG_BG(__fg, __bg, __code)                       \
    ptr_string = (unsigned char *)__code;                               \
    gui_window_string_apply_color_fg_bg (&ptr_string, stdscr);          \
    LONGS_EQUAL(__fg, gui_window_current_style_fg);                     \
    LONGS_EQUAL(__bg, gui_window_current_style_bg);

TEST_GROUP(GuiCursesWindow)
{
};

/*
 * Test functions:
 *   gui_window_set_color_bold
 *   gui_window_set_custom_color_fg (bold of light colors)
 */

TEST(GuiCursesWindow, ColorBold)
{
    struct t_gui_color *old_colors;
    WINDOW win;
    int old_color_attr, old_color_bold, color_default, color_darkgray;
    int color_lightred;

    old_colors = gui_weechat_colors;
    old_color_attr = gui_window_current_color_attr;
    old_color_bold = gui_window_current_color_bold;

    /* Terminal with less than 16 colors: light colors are displayed bold. */
    gui_weechat_colors = gui_weechat_colors_bold;
    gui_window_current_color_attr = 0;
    gui_window_current_color_bold = 0;
    memset (&win, 0, sizeof (win));

    color_default = gui_color_search ("default");
    color_darkgray = gui_color_search ("darkgray");
    color_lightred = gui_color_search ("lightred");

    /* Light color: bold is set to display it, not the bold attribute. */
    gui_window_set_custom_color_fg (
        &win, color_darkgray | GUI_COLOR_EXTENDED_KEEPATTR_FLAG);
    LONGS_EQUAL(1, gui_window_current_color_bold);
    LONGS_EQUAL(0, gui_window_current_color_attr & A_BOLD);
    LONGS_EQUAL(A_BOLD, win._attrs & A_BOLD);

    /* Bold attribute set then removed: bold of light color is kept. */
    gui_window_set_color_style (&win, A_BOLD);
    LONGS_EQUAL(A_BOLD, gui_window_current_color_attr & A_BOLD);
    gui_window_remove_color_style (&win, A_BOLD);
    LONGS_EQUAL(0, gui_window_current_color_attr & A_BOLD);
    LONGS_EQUAL(1, gui_window_current_color_bold);
    LONGS_EQUAL(A_BOLD, win._attrs & A_BOLD);

    /* Other color with attributes kept: bold of light color is removed. */
    gui_window_set_custom_color_fg (
        &win, color_default | GUI_COLOR_EXTENDED_KEEPATTR_FLAG);
    LONGS_EQUAL(0, gui_window_current_color_bold);
    LONGS_EQUAL(0, gui_window_current_color_attr & A_BOLD);
    LONGS_EQUAL(0, win._attrs & A_BOLD);

    /* Bold attribute is kept with another color. */
    gui_window_set_color_style (&win, A_BOLD);
    gui_window_set_custom_color_fg (
        &win, color_darkgray | GUI_COLOR_EXTENDED_KEEPATTR_FLAG);
    gui_window_set_custom_color_fg (
        &win, color_default | GUI_COLOR_EXTENDED_KEEPATTR_FLAG);
    LONGS_EQUAL(0, gui_window_current_color_bold);
    LONGS_EQUAL(A_BOLD, gui_window_current_color_attr & A_BOLD);
    LONGS_EQUAL(A_BOLD, win._attrs & A_BOLD);

    /* Extended color: no bold to display it. */
    gui_window_set_custom_color_fg (&win, color_lightred);
    LONGS_EQUAL(1, gui_window_current_color_bold);
    LONGS_EQUAL(0, gui_window_current_color_attr & A_BOLD);
    gui_window_set_custom_color_fg (
        &win,
        214 | GUI_COLOR_EXTENDED_FLAG | GUI_COLOR_EXTENDED_KEEPATTR_FLAG);
    LONGS_EQUAL(0, gui_window_current_color_bold);
    LONGS_EQUAL(0, win._attrs & A_BOLD);

    gui_weechat_colors = old_colors;
    gui_window_current_color_attr = old_color_attr;
    gui_window_current_color_bold = old_color_bold;
}

/*
 * Test functions:
 *   gui_window_reset_style
 *   gui_window_reset_color
 *   gui_window_set_custom_color_fg (bold of option colors)
 */

TEST(GuiCursesWindow, OptionColorBold)
{
    WINDOW win;
    int old_color_attr, old_color_bold, color_blue;

    old_color_attr = gui_window_current_color_attr;
    old_color_bold = gui_window_current_color_bold;

    memset (&win, 0, sizeof (win));
    color_blue = gui_color_search ("blue");

    /* Option color with bold attribute: bold is kept with other colors. */
    config_file_option_set (config_color_chat, "*default", 1);
    LONGS_EQUAL(A_BOLD, gui_color[GUI_COLOR_CHAT]->attributes & A_BOLD);
    LONGS_EQUAL(0, gui_color[GUI_COLOR_CHAT]->bold_light);
    gui_window_reset_style (&win, GUI_COLOR_CHAT);
    LONGS_EQUAL(A_BOLD, win._attrs & A_BOLD);
    gui_window_set_custom_color_fg (
        &win, color_blue | GUI_COLOR_EXTENDED_KEEPATTR_FLAG);
    LONGS_EQUAL(A_BOLD, win._attrs & A_BOLD);
    gui_window_reset_color (&win, GUI_COLOR_CHAT);
    LONGS_EQUAL(A_BOLD, win._attrs & A_BOLD);
    config_file_option_reset (config_color_chat, 1);

    /*
     * Light option color on a terminal with less than 16 colors: bold is
     * kept when the bold attribute is removed, and removed with another
     * color.
     */
    config_file_option_set (config_look_color_basic_force_bold, "on", 1);
    config_file_option_set (config_color_chat, "lightred", 1);
    LONGS_EQUAL(0, gui_color[GUI_COLOR_CHAT]->attributes & A_BOLD);
    LONGS_EQUAL(1, gui_color[GUI_COLOR_CHAT]->bold_light);
    gui_window_reset_style (&win, GUI_COLOR_CHAT);
    LONGS_EQUAL(A_BOLD, win._attrs & A_BOLD);
    gui_window_set_color_style (&win, A_BOLD);
    gui_window_remove_color_style (&win, A_BOLD);
    LONGS_EQUAL(A_BOLD, win._attrs & A_BOLD);
    gui_window_set_custom_color_fg (
        &win, color_blue | GUI_COLOR_EXTENDED_KEEPATTR_FLAG);
    LONGS_EQUAL(0, win._attrs & A_BOLD);

    /*
     * Light option color with bold attribute: bold is kept when the bold
     * attribute is removed (light color), and kept with another color while
     * the bold attribute is set.
     */
    config_file_option_set (config_color_chat, "*lightred", 1);
    LONGS_EQUAL(A_BOLD, gui_color[GUI_COLOR_CHAT]->attributes & A_BOLD);
    LONGS_EQUAL(1, gui_color[GUI_COLOR_CHAT]->bold_light);
    gui_window_reset_style (&win, GUI_COLOR_CHAT);
    LONGS_EQUAL(A_BOLD, win._attrs & A_BOLD);
    LONGS_EQUAL(A_BOLD, gui_window_current_color_attr & A_BOLD);
    gui_window_set_custom_color_fg (
        &win, color_blue | GUI_COLOR_EXTENDED_KEEPATTR_FLAG);
    LONGS_EQUAL(A_BOLD, win._attrs & A_BOLD);
    gui_window_reset_style (&win, GUI_COLOR_CHAT);
    gui_window_remove_color_style (&win, A_BOLD);
    LONGS_EQUAL(A_BOLD, win._attrs & A_BOLD);
    gui_window_set_custom_color_fg (
        &win, color_blue | GUI_COLOR_EXTENDED_KEEPATTR_FLAG);
    LONGS_EQUAL(0, win._attrs & A_BOLD);
    config_file_option_reset (config_color_chat, 1);
    config_file_option_reset (config_look_color_basic_force_bold, 1);

    gui_window_current_color_attr = old_color_attr;
    gui_window_current_color_bold = old_color_bold;
}

/*
 * Test functions:
 *   gui_window_string_apply_color_fg_bg
 *   gui_window_set_custom_color_fg_bg
 */

TEST(GuiCursesWindow, StringApplyColorFgBg)
{
    unsigned char *ptr_string;
    int saved_term_colors, saved_fg, saved_bg, i;

    saved_term_colors = gui_color_term_colors;
    saved_fg = gui_window_current_style_fg;
    saved_bg = gui_window_current_style_bg;

    for (i = 0; i < 2; i++)
    {
        /* Test with 256 colors, then 8 colors (like TERM=xterm). */
        gui_color_term_colors = (i == 0) ? 256 : 8;

        /* Valid WeeChat colors: black on blue. */
        WEE_CHECK_APPLY_FG_BG(
            gui_weechat_colors[1].foreground,
            (i == 0) ?
            gui_weechat_colors[9].background : gui_weechat_colors[9].foreground,
            "01~09");

        /* Extended color for background. */
        WEE_CHECK_APPLY_FG_BG(gui_weechat_colors[1].foreground, 214,
                              "01~@00214");

        /* Invalid WeeChat colors for background: current one is kept. */
        WEE_CHECK_APPLY_FG_BG(gui_weechat_colors[1].foreground, 214,
                              "01~17");
        WEE_CHECK_APPLY_FG_BG(gui_weechat_colors[1].foreground, 214,
                              "01,18");
        WEE_CHECK_APPLY_FG_BG(gui_weechat_colors[1].foreground, 214,
                              "01,99");

        /* Invalid WeeChat color for foreground: current one is kept. */
        WEE_CHECK_APPLY_FG_BG(
            gui_weechat_colors[1].foreground,
            (i == 0) ?
            gui_weechat_colors[9].background : gui_weechat_colors[9].foreground,
            "99~09");
    }

    gui_color_term_colors = saved_term_colors;
    /* Remove pairs cached with 8 colors (index depends on number of colors). */
    gui_color_reset_pairs ();
    gui_window_current_style_fg = saved_fg;
    gui_window_current_style_bg = saved_bg;
}

/*
 * Test functions:
 *   gui_window_set_color_style
 *   gui_window_remove_color_style
 */

TEST(GuiCursesWindow, ColorStyle)
{
    int saved_attr;

    saved_attr = gui_window_current_color_attr;
    gui_window_current_color_attr = 0;

    gui_window_set_color_style (stdscr, A_BOLD);
    gui_window_set_color_style (stdscr, A_REVERSE);
    gui_window_set_color_style (stdscr, A_UNDERLINE);
    LONGS_EQUAL(A_BOLD | A_REVERSE | A_UNDERLINE,
                gui_window_current_color_attr);

    /* Remove one attribute: other attributes are kept. */
    gui_window_remove_color_style (stdscr, A_BOLD);
    LONGS_EQUAL(A_REVERSE | A_UNDERLINE, gui_window_current_color_attr);

    /* Remove an attribute not set: nothing changed. */
    gui_window_remove_color_style (stdscr, A_BOLD);
    LONGS_EQUAL(A_REVERSE | A_UNDERLINE, gui_window_current_color_attr);

    /* Remove two attributes. */
    gui_window_remove_color_style (stdscr, A_REVERSE | A_UNDERLINE);
    LONGS_EQUAL(0, gui_window_current_color_attr);

    gui_window_current_color_attr = saved_attr;
}

/*
 * Test functions:
 *   gui_window_user_style_push
 *   gui_window_user_style_pop
 *   gui_window_user_style_reset
 */

TEST(GuiCursesWindow, UserStyle)
{
    int saved_fg, saved_bg, saved_emphasis, i;

    saved_fg = gui_window_current_style_fg;
    saved_bg = gui_window_current_style_bg;
    saved_emphasis = gui_window_current_emphasis;

    gui_window_user_style_reset ();
    LONGS_EQUAL(0, gui_window_user_style_depth);

    /* Pop with empty stack: no effect. */
    gui_window_current_style_fg = 1;
    gui_window_current_style_bg = 2;
    gui_window_user_style_pop (stdscr);
    LONGS_EQUAL(0, gui_window_user_style_depth);
    LONGS_EQUAL(1, gui_window_current_style_fg);
    LONGS_EQUAL(2, gui_window_current_style_bg);

    /* Nested push/pop. */
    gui_window_current_emphasis = 0;
    gui_window_user_style_push (stdscr);
    LONGS_EQUAL(1, gui_window_user_style_depth);
    gui_window_current_style_fg = 3;
    gui_window_current_style_bg = 4;
    gui_window_current_emphasis = 1;
    gui_window_user_style_push (stdscr);
    LONGS_EQUAL(2, gui_window_user_style_depth);
    gui_window_current_style_fg = 5;
    gui_window_current_style_bg = 6;
    gui_window_current_emphasis = 0;
    gui_window_user_style_pop (stdscr);
    LONGS_EQUAL(1, gui_window_user_style_depth);
    LONGS_EQUAL(3, gui_window_current_style_fg);
    LONGS_EQUAL(4, gui_window_current_style_bg);
    /* Emphasis is not restored (it is toggled by search in buffer). */
    LONGS_EQUAL(0, gui_window_current_emphasis);
    gui_window_current_emphasis = 1;
    gui_window_user_style_pop (stdscr);
    LONGS_EQUAL(0, gui_window_user_style_depth);
    LONGS_EQUAL(1, gui_window_current_style_fg);
    LONGS_EQUAL(2, gui_window_current_style_bg);
    LONGS_EQUAL(1, gui_window_current_emphasis);

    /* Stack overflow: extra pops do nothing until the stack is reached. */
    for (i = 0; i < 36; i++)
    {
        gui_window_current_style_fg = 100 + i;
        gui_window_user_style_push (stdscr);
    }
    LONGS_EQUAL(36, gui_window_user_style_depth);
    gui_window_current_style_fg = 999;
    for (i = 0; i < 4; i++)
    {
        gui_window_user_style_pop (stdscr);
        LONGS_EQUAL(999, gui_window_current_style_fg);
    }
    LONGS_EQUAL(32, gui_window_user_style_depth);
    gui_window_user_style_pop (stdscr);
    LONGS_EQUAL(131, gui_window_current_style_fg);

    /* Reset. */
    gui_window_user_style_reset ();
    LONGS_EQUAL(0, gui_window_user_style_depth);

    gui_window_current_style_fg = saved_fg;
    gui_window_current_style_bg = saved_bg;
    gui_window_current_emphasis = saved_emphasis;
}

/*
 * Test functions:
 *   gui_window_read_terminal_size
 */

TEST(GuiCursesWindow, ReadTerminalSize)
{
    int saved_cols, saved_lines, y, x;

    /* Fake ncurses: position is (0,0), size is LINES x COLS. */
    y = -1;
    x = -1;
    getyx (stdscr, y, x);
    LONGS_EQUAL(0, y);
    LONGS_EQUAL(0, x);
    getmaxyx (stdscr, y, x);
    LONGS_EQUAL(LINES, y);
    LONGS_EQUAL(COLS, x);

    /* Size of a real terminal is read with ioctl: not tested. */
    if (isatty (fileno (stdout)))
        return;

    saved_cols = gui_term_cols;
    saved_lines = gui_term_lines;

    gui_term_cols = 0;
    gui_term_lines = 0;
    gui_window_read_terminal_size ();
    LONGS_EQUAL(COLS, gui_term_cols);
    LONGS_EQUAL(LINES, gui_term_lines);

    gui_term_cols = saved_cols;
    gui_term_lines = saved_lines;
}
