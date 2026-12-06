/*
 * SPDX-FileCopyrightText: 2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* Test buflist mouse actions */

#include "CppUTest/TestHarness.h"

#include "tests.h"
#include "tests-record.h"

extern "C"
{
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "src/core/core-arraylist.h"
#include "src/core/core-hashtable.h"
#include "src/core/core-string.h"
#include "src/gui/gui-buffer.h"
#include "src/gui/gui-window.h"
#include "src/plugins/weechat-plugin.h"
#include "src/plugins/buflist/buflist.h"
#include "src/plugins/buflist/buflist-bar-item.h"
#include "src/plugins/buflist/buflist-mouse.h"

extern struct t_hashtable *buflist_focus_cb (const void *pointer, void *data,
                                             struct t_hashtable *info);
extern void buflist_mouse_move_buffer (const char *key,
                                       struct t_gui_buffer *buffer,
                                       int number2);
extern void buflist_mouse_move_current_buffer (const char *item_name,
                                               int direction);
extern int buflist_hsignal_cb (const void *pointer, void *data,
                               const char *signal,
                               struct t_hashtable *hashtable);
extern char *buflist_bar_item_buflist_cb (const void *pointer, void *data,
                                          struct t_gui_bar_item *item,
                                          struct t_gui_window *window,
                                          struct t_gui_buffer *buffer,
                                          struct t_hashtable *extra_info);
}

TEST_GROUP(BuflistMouse)
{
    struct t_gui_buffer *buffer1 = NULL, *buffer2 = NULL, *buffer3 = NULL;
    struct t_hashtable *info = NULL;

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

    /* Build the list of buffers displayed in the bar item "buflist". */
    void build_list ()
    {
        char *str;

        str = buflist_bar_item_buflist_cb ((const void *)0, NULL,
                                           buflist_bar_item_buflist[0],
                                           gui_windows, NULL, NULL);
        free (str);
    }

    /* Call the focus callback with a bar item and a line. */
    void focus (const char *item_name, const char *line)
    {
        hashtable_remove_all (info);
        if (item_name)
            hashtable_set (info, "_bar_item_name", item_name);
        if (line)
            hashtable_set (info, "_bar_item_line", line);
        POINTERS_EQUAL(info, buflist_focus_cb (NULL, NULL, info));
    }

    /* Send the mouse hsignal for a key on buffers. */
    void hsignal (const char *key, struct t_gui_buffer *buffer, int number2)
    {
        struct t_hashtable *hashtable;
        char str_value[64];

        hashtable = hashtable_new (32,
                                   WEECHAT_HASHTABLE_STRING,
                                   WEECHAT_HASHTABLE_STRING,
                                   NULL, NULL);
        CHECK(hashtable);
        hashtable_set (hashtable, "_key", key);
        hashtable_set (hashtable, "_bar_item_name", "buflist");
        snprintf (str_value, sizeof (str_value),
                  "0x%lx", (unsigned long)buffer);
        hashtable_set (hashtable, "pointer", str_value);
        snprintf (str_value, sizeof (str_value),
                  "%d", (buffer) ? buffer->number : -1);
        hashtable_set (hashtable, "number", str_value);
        snprintf (str_value, sizeof (str_value), "%d", number2);
        hashtable_set (hashtable, "number2", str_value);
        hashtable_set (hashtable, "full_name",
                       (buffer) ? buffer->full_name : "");
        LONGS_EQUAL(WEECHAT_RC_OK,
                    buflist_hsignal_cb (NULL, NULL, BUFLIST_MOUSE_HSIGNAL,
                                        hashtable));
        hashtable_free (hashtable);
    }

    void setup ()
    {
        run_cmd_quiet ("/mute /set buflist.look.display_conditions "
                       "\"${buffer.local_variables.buflist_test}\"");
        buffer1 = new_buffer ("test1");
        buffer2 = new_buffer ("test2");
        buffer3 = new_buffer ("test3");
        info = hashtable_new (32,
                              WEECHAT_HASHTABLE_STRING,
                              WEECHAT_HASHTABLE_STRING,
                              NULL, NULL);
        CHECK(info);
        build_list ();
        gui_window_switch_to_buffer (gui_windows, buffer1, 0);
    }

    void teardown ()
    {
        record_stop ();
        gui_window_switch_to_buffer (gui_windows, gui_buffers, 0);
        hashtable_free (info);
        info = NULL;
        gui_buffer_close (buffer1);
        gui_buffer_close (buffer2);
        gui_buffer_close (buffer3);
        buffer1 = NULL;
        buffer2 = NULL;
        buffer3 = NULL;
        run_cmd_quiet ("/mute /unset -mask buflist.*");
        build_list ();
    }
};

/*
 * Test functions:
 *   buflist_focus_cb
 */

TEST(BuflistMouse, FocusCb)
{
    char str_pointer[64];

    /* Invalid item or line: no buffer. */
    focus (NULL, "0");
    STRCMP_EQUAL("0x0", (const char *)hashtable_get (info, "pointer"));
    STRCMP_EQUAL("-1", (const char *)hashtable_get (info, "number"));
    STRCMP_EQUAL("", (const char *)hashtable_get (info, "full_name"));
    STRCMP_EQUAL("", (const char *)hashtable_get (info, "localvar_type"));
    focus ("xxx", "0");
    STRCMP_EQUAL("0x0", (const char *)hashtable_get (info, "pointer"));
    focus ("buflist2", "0");
    STRCMP_EQUAL("0x0", (const char *)hashtable_get (info, "pointer"));
    focus ("buflist", NULL);
    STRCMP_EQUAL("0x0", (const char *)hashtable_get (info, "pointer"));
    focus ("buflist", "abc");
    STRCMP_EQUAL("0x0", (const char *)hashtable_get (info, "pointer"));
    focus ("buflist", "-1");
    STRCMP_EQUAL("0x0", (const char *)hashtable_get (info, "pointer"));
    focus ("buflist", "3");
    STRCMP_EQUAL("0x0", (const char *)hashtable_get (info, "pointer"));

    /* Valid lines. */
    focus ("buflist", "0");
    snprintf (str_pointer, sizeof (str_pointer),
              "0x%lx", (unsigned long)buffer1);
    STRCMP_EQUAL(str_pointer, (const char *)hashtable_get (info, "pointer"));
    STRCMP_EQUAL("core", (const char *)hashtable_get (info, "plugin"));
    STRCMP_EQUAL("core.test1",
                 (const char *)hashtable_get (info, "full_name"));
    STRCMP_EQUAL("test1", (const char *)hashtable_get (info, "name"));
    LONGS_EQUAL(buffer1->number,
                atoi ((const char *)hashtable_get (info, "number")));
    STRCMP_EQUAL("", (const char *)hashtable_get (info, "localvar_type"));
    STRCMP_EQUAL("", (const char *)hashtable_get (info, "localvar_server"));
    STRCMP_EQUAL("", (const char *)hashtable_get (info, "localvar_channel"));
    STRCMP_EQUAL("", (const char *)hashtable_get (info, "localvar_lag"));

    gui_buffer_set (buffer3, "localvar_set_type", "channel");
    gui_buffer_set (buffer3, "localvar_set_server", "libera");
    gui_buffer_set (buffer3, "localvar_set_channel", "#test");
    gui_buffer_set (buffer3, "localvar_set_lag", "2.5");
    focus ("buflist", "2");
    STRCMP_EQUAL("core.test3",
                 (const char *)hashtable_get (info, "full_name"));
    STRCMP_EQUAL("channel",
                 (const char *)hashtable_get (info, "localvar_type"));
    STRCMP_EQUAL("libera",
                 (const char *)hashtable_get (info, "localvar_server"));
    STRCMP_EQUAL("#test",
                 (const char *)hashtable_get (info, "localvar_channel"));
    STRCMP_EQUAL("2.5", (const char *)hashtable_get (info, "localvar_lag"));

    /* Buffer closed after the list was built: no buffer. */
    gui_buffer_close (buffer3);
    focus ("buflist", "2");
    STRCMP_EQUAL("0x0", (const char *)hashtable_get (info, "pointer"));
    STRCMP_EQUAL("", (const char *)hashtable_get (info, "full_name"));
    buffer3 = new_buffer ("test3");
}

/*
 * Test functions:
 *   buflist_mouse_move_buffer
 */

TEST(BuflistMouse, MoveBuffer)
{
    int number1, last_number;

    number1 = buffer1->number;

    /* Move to a given number. */
    buflist_mouse_move_buffer ("button1", buffer3, number1);
    LONGS_EQUAL(number1, buffer3->number);
    LONGS_EQUAL(number1 + 1, buffer1->number);

    /* Gesture up outside buflist: move to first position. */
    buflist_mouse_move_buffer ("button1-gesture-up", buffer2, -1);
    LONGS_EQUAL(1, buffer2->number);
    buflist_mouse_move_buffer ("button1-gesture-left-long", buffer2, -1);
    LONGS_EQUAL(1, buffer2->number);

    /* Gesture down outside buflist: move to last position. */
    last_number = last_gui_buffer->number;
    buflist_mouse_move_buffer ("button1-gesture-down", buffer2, -1);
    LONGS_EQUAL(last_number, buffer2->number);
    POINTERS_EQUAL(buffer2, last_gui_buffer);
    buflist_mouse_move_buffer ("button1-gesture-up", buffer2, -1);
    LONGS_EQUAL(1, buffer2->number);
    buflist_mouse_move_buffer ("button1-gesture-right", buffer2, -1);
    LONGS_EQUAL(last_number, buffer2->number);

    /* Option disabled: no move. */
    run_cmd_quiet ("/mute /set buflist.look.mouse_move_buffer off");
    buflist_mouse_move_buffer ("button1-gesture-up", buffer2, -1);
    LONGS_EQUAL(last_number, buffer2->number);
}

/*
 * Test functions:
 *   buflist_mouse_move_current_buffer
 */

TEST(BuflistMouse, MoveCurrentBuffer)
{
    /* Invalid item. */
    buflist_mouse_move_current_buffer (NULL, 1);
    buflist_mouse_move_current_buffer ("xxx", 1);
    buflist_mouse_move_current_buffer ("buflist2", 1);
    POINTERS_EQUAL(buffer1, gui_current_window->buffer);

    /* Next buffers, with wrap-around. */
    buflist_mouse_move_current_buffer ("buflist", 1);
    POINTERS_EQUAL(buffer2, gui_current_window->buffer);
    buflist_mouse_move_current_buffer ("buflist", 1);
    POINTERS_EQUAL(buffer3, gui_current_window->buffer);
    buflist_mouse_move_current_buffer ("buflist", 1);
    POINTERS_EQUAL(buffer1, gui_current_window->buffer);

    /* Previous buffers, with wrap-around. */
    buflist_mouse_move_current_buffer ("buflist", -1);
    POINTERS_EQUAL(buffer3, gui_current_window->buffer);
    buflist_mouse_move_current_buffer ("buflist", -1);
    POINTERS_EQUAL(buffer2, gui_current_window->buffer);

    /* Merged buffers are skipped (same number). */
    gui_buffer_merge (buffer3, buffer2);
    build_list ();
    gui_window_switch_to_buffer (gui_windows, buffer1, 0);
    buflist_mouse_move_current_buffer ("buflist", 1);
    LONGS_EQUAL(buffer2->number, gui_current_window->buffer->number);
    buflist_mouse_move_current_buffer ("buflist", 1);
    POINTERS_EQUAL(buffer1, gui_current_window->buffer);
    gui_buffer_unmerge (buffer3, -1);
    build_list ();

    /* Current buffer not in list: no switch. */
    gui_window_switch_to_buffer (gui_windows, gui_buffers, 0);
    buflist_mouse_move_current_buffer ("buflist", 1);
    POINTERS_EQUAL(gui_buffers, gui_current_window->buffer);

    /* Only one buffer in list: no switch. */
    gui_buffer_set (buffer2, "localvar_del_buflist_test", "");
    gui_buffer_set (buffer3, "localvar_del_buflist_test", "");
    build_list ();
    gui_window_switch_to_buffer (gui_windows, buffer1, 0);
    buflist_mouse_move_current_buffer ("buflist", 1);
    POINTERS_EQUAL(buffer1, gui_current_window->buffer);

    /* Empty list: no switch. */
    gui_buffer_set (buffer1, "localvar_del_buflist_test", "");
    build_list ();
    buflist_mouse_move_current_buffer ("buflist", 1);
    POINTERS_EQUAL(buffer1, gui_current_window->buffer);
}

/*
 * Test functions:
 *   buflist_hsignal_cb
 */

TEST(BuflistMouse, HsignalCb)
{
    struct t_hashtable *hashtable;
    int number1;

    /* Missing or invalid keys: nothing done. */
    hashtable = hashtable_new (32,
                               WEECHAT_HASHTABLE_STRING,
                               WEECHAT_HASHTABLE_STRING,
                               NULL, NULL);
    CHECK(hashtable);
    LONGS_EQUAL(WEECHAT_RC_OK,
                buflist_hsignal_cb (NULL, NULL, BUFLIST_MOUSE_HSIGNAL,
                                    hashtable));
    hashtable_set (hashtable, "_key", "button1");
    hashtable_set (hashtable, "pointer", "zzz");
    hashtable_set (hashtable, "number", "1");
    hashtable_set (hashtable, "number2", "1");
    hashtable_set (hashtable, "full_name", "core.test2");
    LONGS_EQUAL(WEECHAT_RC_OK,
                buflist_hsignal_cb (NULL, NULL, BUFLIST_MOUSE_HSIGNAL,
                                    hashtable));
    hashtable_set (hashtable, "pointer", "0x0");
    hashtable_set (hashtable, "number", "abc");
    LONGS_EQUAL(WEECHAT_RC_OK,
                buflist_hsignal_cb (NULL, NULL, BUFLIST_MOUSE_HSIGNAL,
                                    hashtable));
    hashtable_set (hashtable, "number", "1");
    hashtable_set (hashtable, "number2", "abc");
    LONGS_EQUAL(WEECHAT_RC_OK,
                buflist_hsignal_cb (NULL, NULL, BUFLIST_MOUSE_HSIGNAL,
                                    hashtable));
    hashtable_free (hashtable);
    POINTERS_EQUAL(buffer1, gui_current_window->buffer);

    /* Left button on a buffer: switch to this buffer. */
    hsignal ("button1", buffer2, buffer2->number);
    POINTERS_EQUAL(buffer2, gui_current_window->buffer);

    /* Without jump to visited buffers (default). */
    hsignal ("button1", buffer2, buffer2->number);
    POINTERS_EQUAL(buffer2, gui_current_window->buffer);
    hsignal ("button2", buffer2, buffer2->number);
    POINTERS_EQUAL(buffer2, gui_current_window->buffer);

    /* Left button on current buffer: jump to previously visited buffer. */
    run_cmd_quiet ("/mute /set buflist.look.mouse_jump_visited_buffer on");
    hsignal ("button1", buffer2, buffer2->number);
    CHECK(gui_current_window->buffer != buffer2);

    /* Middle button on current buffer: jump to next visited buffer. */
    hsignal ("button2", gui_current_window->buffer,
             gui_current_window->buffer->number);
    POINTERS_EQUAL(buffer2, gui_current_window->buffer);

    /* Middle button on another buffer: nothing done. */
    hsignal ("button2", buffer3, buffer3->number);
    POINTERS_EQUAL(buffer2, gui_current_window->buffer);

    run_cmd_quiet ("/mute /unset buflist.look.mouse_jump_visited_buffer");

    /* Left button released on another buffer: move buffer. */
    number1 = buffer1->number;
    hsignal ("button1", buffer3, number1);
    LONGS_EQUAL(number1, buffer3->number);
    LONGS_EQUAL(number1 + 1, buffer1->number);

    /* Gesture: move buffer. */
    hsignal ("button1-gesture-up", buffer3, -1);
    LONGS_EQUAL(1, buffer3->number);
    hsignal ("button1-gesture-down", buffer3, -1);
    POINTERS_EQUAL(buffer3, last_gui_buffer);

    /* Click or gesture on a line without buffer: nothing done. */
    build_list ();
    gui_window_switch_to_buffer (gui_windows, buffer1, 0);
    number1 = buffer1->number;
    record_start ();
    hsignal ("button1", NULL, -1);
    hsignal ("button1", NULL, buffer2->number);
    hsignal ("button2", NULL, -1);
    hsignal ("button1-gesture-up", NULL, -1);
    hsignal ("button1-gesture-down", NULL, -1);
    RECORD_CHECK_NO_MSG();
    record_stop ();
    POINTERS_EQUAL(buffer1, gui_current_window->buffer);
    LONGS_EQUAL(number1, buffer1->number);

    /* Mouse wheel on a line without buffer: switch to next buffer. */
    hsignal ("wheeldown", NULL, -1);
    POINTERS_EQUAL(buffer2, gui_current_window->buffer);

    /* Mouse wheel: switch to previous/next buffer. */
    build_list ();
    gui_window_switch_to_buffer (gui_windows, buffer1, 0);
    hsignal ("wheeldown", buffer1, buffer1->number);
    POINTERS_EQUAL(buffer2, gui_current_window->buffer);
    hsignal ("ctrl-wheelup", buffer1, buffer1->number);
    POINTERS_EQUAL(buffer1, gui_current_window->buffer);

    /* Mouse wheel disabled. */
    run_cmd_quiet ("/mute /set buflist.look.mouse_wheel off");
    hsignal ("wheeldown", buffer1, buffer1->number);
    POINTERS_EQUAL(buffer1, gui_current_window->buffer);
    hsignal ("wheelup", buffer1, buffer1->number);
    POINTERS_EQUAL(buffer1, gui_current_window->buffer);
}
