/*
 * SPDX-FileCopyrightText: 2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* Test window functions (Curses interface) */

#include "CppUTest/TestHarness.h"

#include "tests.h"

extern "C"
{
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "src/core/weechat.h"
#include "src/core/core-utf8.h"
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
extern char *gui_window_clean_title (const char *title);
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

#define WEE_CHECK_SET_TITLE(__result, __term, __title)                  \
    setenv ("TERM", __term, 1);                                         \
    test_gui_window_set_title (__title, output, sizeof (output));       \
    STRCMP_EQUAL(__result, output);

/*
 * Set terminal title and store what is sent to the terminal (stdout) in
 * "output" (of size "size", including the final '\0').
 */

void
test_gui_window_set_title (const char *title, char *output, int size)
{
    int fd[2], saved_stdout, length;

    output[0] = '\0';

    fflush (stdout);
    if (pipe (fd) != 0)
        return;
    saved_stdout = dup (STDOUT_FILENO);
    dup2 (fd[1], STDOUT_FILENO);
    close (fd[1]);

    gui_window_set_title (title);

    fflush (stdout);
    dup2 (saved_stdout, STDOUT_FILENO);
    close (saved_stdout);

    length = read (fd[0], output, size - 1);
    output[(length > 0) ? length : 0] = '\0';
    close (fd[0]);
}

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

/*
 * Test functions:
 *   gui_window_clean_title
 */

TEST(GuiCursesWindow, CleanTitle)
{
    char *str, *saved_charset;
    int saved_utf8, saved_locale_ok;

    POINTERS_EQUAL(NULL, gui_window_clean_title (NULL));

    WEE_TEST_STR("", gui_window_clean_title (""));
    WEE_TEST_STR("WeeChat \u00e9 \u4e16",
                 gui_window_clean_title ("WeeChat \u00e9 \u4e16"));

    /* WeeChat colors. */
    WEE_TEST_STR("red title",
                 gui_window_clean_title ("\x19" "F03red \x1A\x01title"));

    /* Control chars. */
    WEE_TEST_STR("abc", gui_window_clean_title ("a\x01" "b\x07\t\r\n\x7F" "c"));
    WEE_TEST_STR("a]52;c;QQ==b",
                 gui_window_clean_title ("a\x1B\x1B" "]52;c;QQ==\x07" "b"));
    WEE_TEST_STR("a52;c;QQ==b\u00a0",
                 gui_window_clean_title ("a\xC2\x9D" "52;c;QQ==\xC2\x9C"
                                         "b\xC2\x80\xC2\x9F\u00a0"));

    /* Invalid UTF-8 chars. */
    WEE_TEST_STR("a?b?c", gui_window_clean_title ("a\x9D" "b\x9B" "c"));

    /* Terminal charset is not UTF-8. */
    saved_utf8 = local_utf8;
    saved_charset = weechat_local_charset;
    saved_locale_ok = weechat_locale_ok;
    local_utf8 = 0;
    weechat_local_charset = strdup ("ISO-8859-1");
    weechat_locale_ok = 1;
    str = gui_window_clean_title ("\u00e9 \u00e0");
    free (weechat_local_charset);
    local_utf8 = saved_utf8;
    weechat_local_charset = saved_charset;
    weechat_locale_ok = saved_locale_ok;
    STRCMP_EQUAL("\xE9 \xE0", str);
    free (str);
}

/*
 * Test functions:
 *   gui_window_set_title
 */

TEST(GuiCursesWindow, SetTitle)
{
    const char *ptr_term;
    char *saved_term, output[1024];

    ptr_term = getenv ("TERM");
    saved_term = (ptr_term) ? strdup (ptr_term) : NULL;

    /* No title: nothing is sent. */
    WEE_CHECK_SET_TITLE("", "xterm", NULL);
    WEE_CHECK_SET_TITLE("", "xterm", "");

    /* Title is evaluated, control chars are removed. */
    WEE_CHECK_SET_TITLE("\x1B]0;test 3\x07", "xterm", "test ${calc:1+2}");
    WEE_CHECK_SET_TITLE("\x1B]0;]52;c;QQ==\x07", "xterm",
                        "${\\x1b]52;c;QQ==\\x07}");
    WEE_CHECK_SET_TITLE("\x1Bkab\x1B\\" "\x1B]0;ab\x07", "screen", "a\x07" "b");
    WEE_CHECK_SET_TITLE("\x1Bkab\x1B\\" "\x1B]0;ab\x07", "tmux", "a\x07" "b");
    WEE_CHECK_SET_TITLE("\x1B]lab\x1B\\", "sun-cmd", "a\x07" "b");
    WEE_CHECK_SET_TITLE("\x1B&f0k3Dab", "hpterm", "a\x07" "b");

    /* TERM is not set: nothing is sent. */
    unsetenv ("TERM");
    test_gui_window_set_title ("test", output, sizeof (output));
    STRCMP_EQUAL("", output);

    if (saved_term)
        setenv ("TERM", saved_term, 1);
    free (saved_term);
}
