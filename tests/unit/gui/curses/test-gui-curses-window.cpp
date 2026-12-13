/*
 * SPDX-FileCopyrightText: 2026 Sébastien Helleu <flashcode@flashtux.org>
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

/* Test window functions (Curses interface) */

#include "CppUTest/TestHarness.h"

extern "C"
{
#include <stdio.h>
#include <unistd.h>
#include "src/gui/curses/headless/ncurses-fake.h"
#include "src/gui/gui-color.h"
#include "src/gui/curses/gui-curses-color.h"
#include "src/gui/curses/gui-curses-main.h"
#include "src/gui/curses/gui-curses-window.h"

extern int gui_window_current_style_fg;
extern int gui_window_current_style_bg;
extern int gui_color_term_colors;
extern void gui_window_string_apply_color_fg_bg (unsigned char **string,
                                                 WINDOW *window);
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
        /* test with 256 colors, then 8 colors (like TERM=xterm) */
        gui_color_term_colors = (i == 0) ? 256 : 8;

        /* valid WeeChat colors: black on blue */
        WEE_CHECK_APPLY_FG_BG(
            gui_weechat_colors[1].foreground,
            (i == 0) ?
            gui_weechat_colors[9].background : gui_weechat_colors[9].foreground,
            "01~09");

        /* extended color for background */
        WEE_CHECK_APPLY_FG_BG(gui_weechat_colors[1].foreground, 214,
                              "01~@00214");

        /* invalid WeeChat colors for background: current one is kept */
        WEE_CHECK_APPLY_FG_BG(gui_weechat_colors[1].foreground, 214,
                              "01~17");
        WEE_CHECK_APPLY_FG_BG(gui_weechat_colors[1].foreground, 214,
                              "01,18");
        WEE_CHECK_APPLY_FG_BG(gui_weechat_colors[1].foreground, 214,
                              "01,99");
    }

    gui_color_term_colors = saved_term_colors;
    /* remove pairs cached with 8 colors (index depends on number of colors) */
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

    /* remove one attribute: other attributes are kept */
    gui_window_remove_color_style (stdscr, A_BOLD);
    LONGS_EQUAL(A_REVERSE | A_UNDERLINE, gui_window_current_color_attr);

    /* remove an attribute not set: nothing changed */
    gui_window_remove_color_style (stdscr, A_BOLD);
    LONGS_EQUAL(A_REVERSE | A_UNDERLINE, gui_window_current_color_attr);

    /* remove two attributes */
    gui_window_remove_color_style (stdscr, A_REVERSE | A_UNDERLINE);
    LONGS_EQUAL(0, gui_window_current_color_attr);

    gui_window_current_color_attr = saved_attr;
}

/*
 * Test functions:
 *   gui_window_read_terminal_size
 */

TEST(GuiCursesWindow, ReadTerminalSize)
{
    int saved_cols, saved_lines, y, x;

    /* fake ncurses: position is (0,0), size is LINES x COLS */
    y = -1;
    x = -1;
    getyx (stdscr, y, x);
    LONGS_EQUAL(0, y);
    LONGS_EQUAL(0, x);
    getmaxyx (stdscr, y, x);
    LONGS_EQUAL(LINES, y);
    LONGS_EQUAL(COLS, x);

    /* size of a real terminal is read with ioctl: not tested */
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
