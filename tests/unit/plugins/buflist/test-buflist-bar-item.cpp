/*
 * SPDX-FileCopyrightText: 2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* Test buflist bar items */

#include "CppUTest/TestHarness.h"

#include "tests.h"

extern "C"
{
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "src/core/core-arraylist.h"
#include "src/core/core-config-file.h"
#include "src/core/core-string.h"
#include "src/gui/gui-bar.h"
#include "src/gui/gui-bar-window.h"
#include "src/gui/gui-buffer.h"
#include "src/gui/gui-hotlist.h"
#include "src/gui/gui-nicklist.h"
#include "src/gui/gui-window.h"
#include "src/plugins/weechat-plugin.h"
#include "src/plugins/buflist/buflist.h"
#include "src/plugins/buflist/buflist-bar-item.h"
#include "src/plugins/buflist/buflist-config.h"

extern int buflist_bar_item_bar_can_scroll (struct t_gui_bar *bar,
                                            const char *item_name);
extern void buflist_bar_item_auto_scroll_bar_window (
    struct t_gui_bar_window *bar_window, int line_number);
extern void buflist_bar_item_auto_scroll (const char *item_name,
                                          int line_number);
extern char *buflist_bar_item_buflist_cb (const void *pointer, void *data,
                                          struct t_gui_bar_item *item,
                                          struct t_gui_window *window,
                                          struct t_gui_buffer *buffer,
                                          struct t_hashtable *extra_info);
}

#define WEE_SET_EXPECTED(...)                                           \
    free (str_expected);                                                \
    str_expected = NULL;                                                \
    CHECK(string_asprintf (&str_expected, __VA_ARGS__) >= 0);

#define WEE_CHECK_BUFLIST(__index, __expected)                          \
    str = buflist_content (__index);                                    \
    STRCMP_EQUAL(__expected, str);                                      \
    free (str);

TEST_GROUP(BuflistBarItem)
{
    struct t_gui_buffer *buffer1 = NULL, *buffer2 = NULL;
    char *str_expected = NULL;

    /* Return content of a buflist bar item (to free after use). */
    char *buflist_content (int index)
    {
        return buflist_bar_item_buflist_cb (
            (const void *)((unsigned long)index), NULL,
            buflist_bar_item_buflist[index], gui_windows, NULL, NULL);
    }

    /* Return the width of buffer numbers (digits of the last number). */
    int number_width ()
    {
        char str_number[32];

        return snprintf (str_number, sizeof (str_number),
                         "%d", last_gui_buffer->number);
    }

    /* Create a buffer displayed in buflist (other buffers are hidden). */
    struct t_gui_buffer *new_buffer (const char *name)
    {
        struct t_gui_buffer *ptr_buffer;

        ptr_buffer = gui_buffer_new (NULL, name,
                                     NULL, NULL, NULL,
                                     NULL, NULL, NULL);
        CHECK(ptr_buffer);
        gui_buffer_set (ptr_buffer, "localvar_set_buflist_test", "1");
        return ptr_buffer;
    }

    void setup ()
    {
        run_cmd_quiet ("/mute /set buflist.look.display_conditions "
                       "\"${buffer.local_variables.buflist_test}\"");
        run_cmd_quiet ("/mute /set buflist.format.buffer "
                       "\"${number}.${name}\"");
        run_cmd_quiet ("/mute /set buflist.format.buffer_current "
                       "\"${number}.${name}*\"");
        buffer1 = new_buffer ("test1");
        buffer2 = new_buffer ("test2");
    }

    void teardown ()
    {
        gui_buffer_close (buffer1);
        gui_buffer_close (buffer2);
        buffer1 = NULL;
        buffer2 = NULL;
        run_cmd_quiet ("/mute /unset -mask buflist.*");
        free (str_expected);
        str_expected = NULL;
    }
};

/*
 * Test functions:
 *   buflist_bar_item_get_name
 */

TEST(BuflistBarItem, GetName)
{
    STRCMP_EQUAL("buflist", buflist_bar_item_get_name (0));
    STRCMP_EQUAL("buflist2", buflist_bar_item_get_name (1));
    STRCMP_EQUAL("buflist5", buflist_bar_item_get_name (4));
}

/*
 * Test functions:
 *   buflist_bar_item_get_index
 */

TEST(BuflistBarItem, GetIndex)
{
    LONGS_EQUAL(-1, buflist_bar_item_get_index (NULL));
    LONGS_EQUAL(-1, buflist_bar_item_get_index (""));
    LONGS_EQUAL(-1, buflist_bar_item_get_index ("xxx"));
    LONGS_EQUAL(-1, buflist_bar_item_get_index ("buflist1"));
    LONGS_EQUAL(-1, buflist_bar_item_get_index ("buflist6"));

    LONGS_EQUAL(0, buflist_bar_item_get_index ("buflist"));
    LONGS_EQUAL(1, buflist_bar_item_get_index ("buflist2"));
    LONGS_EQUAL(4, buflist_bar_item_get_index ("buflist5"));
}

/*
 * Test functions:
 *   buflist_bar_item_get_index_with_pointer
 */

TEST(BuflistBarItem, GetIndexWithPointer)
{
    int i;

    LONGS_EQUAL(-1, buflist_bar_item_get_index_with_pointer (NULL));
    LONGS_EQUAL(-1, buflist_bar_item_get_index_with_pointer (
                    (struct t_gui_bar_item *)0x1));

    for (i = 0; i < BUFLIST_BAR_NUM_ITEMS; i++)
    {
        CHECK(buflist_bar_item_buflist[i]);
        LONGS_EQUAL(i, buflist_bar_item_get_index_with_pointer (
                        buflist_bar_item_buflist[i]));
    }
}

/*
 * Test functions:
 *   buflist_bar_item_bar_can_scroll
 */

TEST(BuflistBarItem, BarCanScroll)
{
    struct t_gui_bar *ptr_bar;

    ptr_bar = gui_bar_search (BUFLIST_BAR_NAME);
    CHECK(ptr_bar);

    LONGS_EQUAL(0, buflist_bar_item_bar_can_scroll (NULL, "buflist"));

    /* Default buflist bar: left, vertical, item "buflist" first. */
    LONGS_EQUAL(1, buflist_bar_item_bar_can_scroll (ptr_bar, "buflist"));
    LONGS_EQUAL(0, buflist_bar_item_bar_can_scroll (ptr_bar, "buflist2"));

    /* Position "right": can scroll. */
    run_cmd_quiet ("/mute /set weechat.bar.buflist.position right");
    LONGS_EQUAL(1, buflist_bar_item_bar_can_scroll (ptr_bar, "buflist"));

    /* Position "top": can not scroll. */
    run_cmd_quiet ("/mute /set weechat.bar.buflist.position top");
    LONGS_EQUAL(0, buflist_bar_item_bar_can_scroll (ptr_bar, "buflist"));
    run_cmd_quiet ("/mute /set weechat.bar.buflist.position left");

    /* Filling "horizontal": can not scroll. */
    run_cmd_quiet ("/mute /set weechat.bar.buflist.filling_left_right "
                   "horizontal");
    LONGS_EQUAL(0, buflist_bar_item_bar_can_scroll (ptr_bar, "buflist"));
    run_cmd_quiet ("/mute /set weechat.bar.buflist.filling_left_right "
                   "vertical");

    /* No items: can not scroll. */
    run_cmd_quiet ("/mute /set weechat.bar.buflist.items \"\"");
    LONGS_EQUAL(0, buflist_bar_item_bar_can_scroll (ptr_bar, "buflist"));

    /* "buflist" is not the first item: can not scroll. */
    run_cmd_quiet ("/mute /set weechat.bar.buflist.items \"time,buflist\"");
    LONGS_EQUAL(0, buflist_bar_item_bar_can_scroll (ptr_bar, "buflist"));

    /* "buflist2" is the first item. */
    run_cmd_quiet ("/mute /set weechat.bar.buflist.items \"buflist2\"");
    LONGS_EQUAL(0, buflist_bar_item_bar_can_scroll (ptr_bar, "buflist"));
    LONGS_EQUAL(1, buflist_bar_item_bar_can_scroll (ptr_bar, "buflist2"));

    run_cmd_quiet ("/mute /set weechat.bar.buflist.items \"buflist\"");

    /* Bar "title": can not scroll. */
    LONGS_EQUAL(0, buflist_bar_item_bar_can_scroll (gui_bar_search ("title"),
                                                    "buflist"));
}

/*
 * Test functions:
 *   buflist_bar_item_auto_scroll_bar_window
 *   buflist_bar_item_auto_scroll
 */

TEST(BuflistBarItem, AutoScroll)
{
    struct t_gui_bar *ptr_bar;
    struct t_gui_bar_window *ptr_bar_window;
    int height;

    ptr_bar = gui_bar_search (BUFLIST_BAR_NAME);
    CHECK(ptr_bar);
    ptr_bar_window = ptr_bar->bar_window;
    CHECK(ptr_bar_window);
    height = ptr_bar_window->height;
    CHECK(height > 1);

    /* No crash with invalid arguments. */
    buflist_bar_item_auto_scroll_bar_window (NULL, 0);
    buflist_bar_item_auto_scroll_bar_window (ptr_bar_window, -1);
    buflist_bar_item_auto_scroll ("buflist", -1);

    ptr_bar_window->scroll_y = 0;

    /* Line displayed: no scroll. */
    buflist_bar_item_auto_scroll_bar_window (ptr_bar_window, 0);
    LONGS_EQUAL(0, ptr_bar_window->scroll_y);
    buflist_bar_item_auto_scroll_bar_window (ptr_bar_window, height - 1);
    LONGS_EQUAL(0, ptr_bar_window->scroll_y);

    /* Line below the bar: scroll (line at 50% of the bar). */
    buflist_bar_item_auto_scroll_bar_window (ptr_bar_window, height + 10);
    LONGS_EQUAL(height + 10 - (((height - 1) * 50) / 100),
                ptr_bar_window->scroll_y);

    /* Line above the bar: scroll. */
    buflist_bar_item_auto_scroll_bar_window (ptr_bar_window, 1);
    LONGS_EQUAL(0, ptr_bar_window->scroll_y);

    /* Auto scroll at 0%: line at top of the bar. */
    run_cmd_quiet ("/mute /set buflist.look.auto_scroll 0");
    ptr_bar_window->scroll_y = 0;
    buflist_bar_item_auto_scroll_bar_window (ptr_bar_window, height + 10);
    LONGS_EQUAL(height + 10, ptr_bar_window->scroll_y);

    /* Auto scroll at 100%: line at bottom of the bar. */
    run_cmd_quiet ("/mute /set buflist.look.auto_scroll 100");
    ptr_bar_window->scroll_y = 0;
    buflist_bar_item_auto_scroll_bar_window (ptr_bar_window, height + 20);
    LONGS_EQUAL(height + 20 - (height - 1), ptr_bar_window->scroll_y);

    /* Auto scroll of all bars with item "buflist" as first item. */
    run_cmd_quiet ("/mute /set buflist.look.auto_scroll 0");
    ptr_bar_window->scroll_y = 0;
    buflist_bar_item_auto_scroll ("buflist", height + 30);
    LONGS_EQUAL(height + 30, ptr_bar_window->scroll_y);

    /* Bars with item "buflist2" as first item: no scroll. */
    ptr_bar_window->scroll_y = 0;
    buflist_bar_item_auto_scroll ("buflist2", height + 40);
    LONGS_EQUAL(0, ptr_bar_window->scroll_y);

    ptr_bar_window->scroll_y = 0;
}

/*
 * Test functions:
 *   buflist_bar_item_update
 */

TEST(BuflistBarItem, Update)
{
    /* No crash with any index. */
    buflist_bar_item_update (-1, 0);
    buflist_bar_item_update (-1, 1);
    buflist_bar_item_update (-1, 2);
    buflist_bar_item_update (0, 0);
    buflist_bar_item_update (4, 0);
    buflist_bar_item_update (5, 0);

    run_cmd_quiet ("/mute /set buflist.look.enabled off");
    buflist_bar_item_update (-1, 0);
    buflist_bar_item_update (-1, 1);
    run_cmd_quiet ("/mute /set buflist.look.enabled on");
}

/*
 * Test functions:
 *   buflist_bar_item_buflist_cb
 */

TEST(BuflistBarItem, BuflistCb)
{
    struct t_gui_buffer *old_buffer;
    char *str;
    int width;

    width = number_width ();

    /* Two buffers. */
    WEE_SET_EXPECTED("%*d.test1\n%*d.test2",
                     width, buffer1->number, width, buffer2->number);
    WEE_CHECK_BUFLIST(0, str_expected);
    LONGS_EQUAL(2, arraylist_size (buflist_list_buffers[0]));
    POINTERS_EQUAL(buffer1, arraylist_get (buflist_list_buffers[0], 0));
    POINTERS_EQUAL(buffer2, arraylist_get (buflist_list_buffers[0], 1));

    /* Short name is used if set. */
    gui_buffer_set (buffer1, "short_name", "t1");
    WEE_SET_EXPECTED("%*d.t1\n%*d.test2",
                     width, buffer1->number, width, buffer2->number);
    WEE_CHECK_BUFLIST(0, str_expected);

    /* Without newline. */
    run_cmd_quiet ("/mute /set buflist.look.add_newline off");
    WEE_SET_EXPECTED("%*d.t1%*d.test2",
                     width, buffer1->number, width, buffer2->number);
    WEE_CHECK_BUFLIST(0, str_expected);
    run_cmd_quiet ("/mute /set buflist.look.add_newline on");

    /* Buffer hidden by display conditions. */
    gui_buffer_set (buffer1, "localvar_del_buflist_test", "");
    WEE_SET_EXPECTED("%*d.test2", width, buffer2->number);
    WEE_CHECK_BUFLIST(0, str_expected);
    LONGS_EQUAL(1, arraylist_size (buflist_list_buffers[0]));
    gui_buffer_set (buffer1, "localvar_set_buflist_test", "1");

    /* Current buffer. */
    old_buffer = gui_windows->buffer;
    gui_window_switch_to_buffer (gui_windows, buffer2, 0);
    WEE_SET_EXPECTED("%*d.t1\n%*d.test2*",
                     width, buffer1->number, width, buffer2->number);
    WEE_CHECK_BUFLIST(0, str_expected);
    gui_window_switch_to_buffer (gui_windows, old_buffer, 0);

    /* Index of buffer displayed. */
    run_cmd_quiet ("/mute /set buflist.format.buffer "
                   "\"${index_displayed}:${name}\"");
    WEE_CHECK_BUFLIST(0, "0:t1\n1:test2");

    /* Other bar items. */
    WEE_CHECK_BUFLIST(1, NULL);
    run_cmd_quiet ("/mute /set buflist.look.use_items 2");
    WEE_CHECK_BUFLIST(1, "0:t1\n1:test2");
    WEE_CHECK_BUFLIST(2, NULL);
    run_cmd_quiet ("/mute /set buflist.look.use_items 1");

    /* Buflist disabled. */
    run_cmd_quiet ("/mute /set buflist.look.enabled off");
    WEE_CHECK_BUFLIST(0, NULL);
    run_cmd_quiet ("/mute /set buflist.look.enabled on");
}

/*
 * Test functions:
 *   buflist_bar_item_buflist_cb (merged buffers)
 */

TEST(BuflistBarItem, BuflistCbMerged)
{
    char *str;
    int number, width;

    width = number_width ();

    run_cmd_quiet ("/mute /set buflist.format.buffer "
                   "\"${number}|${number2}|${merged}|${number_displayed}|"
                   "${name}\"");

    WEE_SET_EXPECTED("%*d|%*d|0|1|test1\n%*d|%*d|0|1|test2",
                     width, buffer1->number, width, buffer1->number,
                     width, buffer2->number, width, buffer2->number);
    WEE_CHECK_BUFLIST(0, str_expected);

    /*
     * Merge buffers: number displayed only on first line (the active buffer
     * is first with the default sort "number,-active").
     */
    gui_buffer_merge (buffer2, buffer1);
    number = buffer1->number;
    LONGS_EQUAL(number, buffer2->number);
    WEE_SET_EXPECTED("%*d|%*d|1|1|test2\n%-*s|%*d|1|0|test1",
                     width, number, width, number, width, " ", width, number);
    WEE_CHECK_BUFLIST(0, str_expected);
}

/*
 * Test functions:
 *   buflist_bar_item_buflist_cb (indent and nick prefix)
 */

TEST(BuflistBarItem, BuflistCbNickPrefix)
{
    struct t_gui_nick *ptr_nick;
    char *str;

    run_cmd_quiet ("/mute /set buflist.format.buffer "
                   "\"[${indent}][${nick_prefix}]${name}\"");
    run_cmd_quiet ("/mute /set buflist.format.indent \"..\"");

    /* Not a channel/private: no indent, no nick prefix. */
    WEE_CHECK_BUFLIST(0, "[][]test1\n[][]test2");

    /* Channel and private buffer: indent, nick prefix disabled. */
    gui_buffer_set (buffer1, "localvar_set_type", "channel");
    gui_buffer_set (buffer2, "localvar_set_type", "private");
    WEE_CHECK_BUFLIST(0, "[..][]test1\n[..][]test2");

    /* Nick prefix enabled (without empty prefix), nick not in channel. */
    run_cmd_quiet ("/mute /set buflist.look.nick_prefix on");
    run_cmd_quiet ("/mute /set buflist.look.nick_prefix_empty off");
    WEE_CHECK_BUFLIST(0, "[..][]test1\n[..][]test2");

    /* Nick prefix enabled, with empty prefix. */
    run_cmd_quiet ("/mute /set buflist.look.nick_prefix_empty on");
    WEE_CHECK_BUFLIST(0, "[..][ ]test1\n[..][ ]test2");

    /* Nick in channel, without prefix. */
    gui_buffer_set (buffer1, "localvar_set_nick", "alice");
    ptr_nick = gui_nicklist_add_nick (buffer1, NULL, "alice", NULL,
                                      " ", NULL, 1);
    CHECK(ptr_nick);
    WEE_CHECK_BUFLIST(0, "[..][ ]test1\n[..][ ]test2");

    /* Nick in channel, with prefix. */
    gui_nicklist_nick_set (buffer1, ptr_nick, "prefix", "@");
    WEE_CHECK_BUFLIST(0, "[..][@]test1\n[..][ ]test2");

    /* Nick with multiple prefixes: only the first one is used. */
    gui_nicklist_nick_set (buffer1, ptr_nick, "prefix", "@+");
    WEE_CHECK_BUFLIST(0, "[..][@]test1\n[..][ ]test2");

    /* Nick with UTF-8 prefixes. */
    gui_nicklist_nick_set (buffer1, ptr_nick, "prefix", "★☆");
    WEE_CHECK_BUFLIST(0, "[..][★]test1\n[..][ ]test2");

    /* Without empty prefix. */
    run_cmd_quiet ("/mute /set buflist.look.nick_prefix_empty off");
    WEE_CHECK_BUFLIST(0, "[..][★]test1\n[..][]test2");

    /* Type "list": indent. */
    gui_buffer_set (buffer2, "localvar_set_type", "list");
    WEE_CHECK_BUFLIST(0, "[..][★]test1\n[..][]test2");
}

/*
 * Test functions:
 *   buflist_bar_item_buflist_cb (hotlist)
 */

TEST(BuflistBarItem, BuflistCbHotlist)
{
    char *str;

    run_cmd_quiet ("/mute /set buflist.format.buffer "
                   "\"${name}:${color_hotlist}:${hotlist_priority}:"
                   "${hotlist_priority_number}${format_hotlist}\"");
    run_cmd_quiet ("/mute /set buflist.format.hotlist \"(${hotlist})\"");
    run_cmd_quiet ("/mute /set buflist.format.hotlist_none \"N\"");
    run_cmd_quiet ("/mute /set buflist.format.hotlist_low \"L\"");
    run_cmd_quiet ("/mute /set buflist.format.hotlist_message \"M\"");
    run_cmd_quiet ("/mute /set buflist.format.hotlist_private \"P\"");
    run_cmd_quiet ("/mute /set buflist.format.hotlist_highlight \"H\"");
    run_cmd_quiet ("/mute /set buflist.format.hotlist_separator \",\"");

    /* No hotlist. */
    WEE_CHECK_BUFLIST(0, "test1:N:none:-1\ntest2:N:none:-1");

    /* Hotlist: low. */
    gui_hotlist_add (buffer1, GUI_HOTLIST_LOW, NULL, 0);
    WEE_CHECK_BUFLIST(0, "test1:L:low:0(L1)\ntest2:N:none:-1");

    /* Hotlist: message (2), low. */
    gui_hotlist_add (buffer1, GUI_HOTLIST_MESSAGE, NULL, 0);
    gui_hotlist_add (buffer1, GUI_HOTLIST_MESSAGE, NULL, 0);
    WEE_CHECK_BUFLIST(0, "test1:M:message:1(M2,L1)\ntest2:N:none:-1");

    /* Hotlist: highlight, private, message (2), low. */
    gui_hotlist_add (buffer1, GUI_HOTLIST_PRIVATE, NULL, 0);
    gui_hotlist_add (buffer1, GUI_HOTLIST_HIGHLIGHT, NULL, 0);
    WEE_CHECK_BUFLIST(0,
                      "test1:H:highlight:3(H1,P1,M2,L1)\n"
                      "test2:N:none:-1");

    /* Hotlist: private on other buffer. */
    gui_hotlist_add (buffer2, GUI_HOTLIST_PRIVATE, NULL, 0);
    WEE_CHECK_BUFLIST(0,
                      "test1:H:highlight:3(H1,P1,M2,L1)\n"
                      "test2:P:private:2(P1)");

    gui_hotlist_remove_buffer (buffer1, 1);
    gui_hotlist_remove_buffer (buffer2, 1);
    WEE_CHECK_BUFLIST(0, "test1:N:none:-1\ntest2:N:none:-1");
}

/*
 * Test functions:
 *   buflist_bar_item_buflist_cb (lag and TLS version)
 */

TEST(BuflistBarItem, BuflistCbLagTls)
{
    char *str;

    run_cmd_quiet ("/mute /set buflist.format.buffer "
                   "\"${name}${format_lag}${format_tls_version}\"");
    run_cmd_quiet ("/mute /set buflist.format.lag "
                   "\" [${buffer.local_variables.lag}]\"");
    run_cmd_quiet ("/mute /set buflist.format.tls_version "
                   "\" (${buffer.local_variables.tls_version})\"");

    WEE_CHECK_BUFLIST(0, "test1\ntest2");

    gui_buffer_set (buffer1, "localvar_set_lag", "1.5");
    gui_buffer_set (buffer2, "localvar_set_tls_version", "TLS1.3");
    WEE_CHECK_BUFLIST(0, "test1 [1.5]\ntest2 (TLS1.3)");

    /* Empty values: not displayed. */
    gui_buffer_set (buffer1, "localvar_set_lag", "");
    gui_buffer_set (buffer2, "localvar_set_tls_version", "");
    WEE_CHECK_BUFLIST(0, "test1\ntest2");
}

/*
 * Test functions:
 *   buflist_bar_item_buflist_cb (numbers)
 */

TEST(BuflistBarItem, BuflistCbNumbers)
{
    struct t_gui_buffer *buffers[10];
    char *str, str_number[32];
    int i, width;

    run_cmd_quiet ("/mute /set buflist.format.buffer "
                   "\"[${number}][${number_zero}][${number_zero2}]\"");
    run_cmd_quiet ("/mute /set buflist.look.display_conditions "
                   "\"${buffer.name} == test1\"");

    /* Create buffers so that the last number has at least 2 digits. */
    for (i = 0; i < 10; i++)
    {
        snprintf (str_number, sizeof (str_number), "test_number_%d", i);
        buffers[i] = gui_buffer_new (NULL, str_number,
                                     NULL, NULL, NULL,
                                     NULL, NULL, NULL);
        CHECK(buffers[i]);
    }
    width = snprintf (str_number, sizeof (str_number),
                      "%d", last_gui_buffer->number);
    CHECK(width >= 2);
    CHECK(buffer1->number < 10);

    WEE_SET_EXPECTED("[%*d][%0*d][%0*d]",
                     width, buffer1->number,
                     width, buffer1->number,
                     width, buffer1->number);
    WEE_CHECK_BUFLIST(0, str_expected);

    for (i = 0; i < 10; i++)
    {
        gui_buffer_close (buffers[i]);
    }
}
