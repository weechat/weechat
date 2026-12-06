/*
 * SPDX-FileCopyrightText: 2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* Test buflist functions */

#include "CppUTest/TestHarness.h"

#include "tests.h"

extern "C"
{
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "src/core/core-arraylist.h"
#include "src/core/core-hdata.h"
#include "src/core/hook/hook-hdata.h"
#include "src/gui/gui-buffer.h"
#include "src/gui/gui-hotlist.h"
#include "src/gui/gui-window.h"
#include "src/plugins/plugin.h"
#include "src/plugins/weechat-plugin.h"
#include "src/plugins/buflist/buflist.h"
#include "src/plugins/buflist/buflist-bar-item.h"

extern int buflist_compare_inactive_merged_buffers (struct t_gui_buffer *buffer1,
                                                    struct t_gui_buffer *buffer2);
extern char *buflist_bar_item_buflist_cb (const void *pointer, void *data,
                                          struct t_gui_bar_item *item,
                                          struct t_gui_window *window,
                                          struct t_gui_buffer *buffer,
                                          struct t_hashtable *extra_info);
}

#define BUFLIST_IRC_SERVER "buflist"

#define WEE_CHECK_BUFLIST(__expected)                                   \
    str = buflist_bar_item_buflist_cb (                                 \
        (const void *)0, NULL, buflist_bar_item_buflist[0],             \
        gui_windows, NULL, NULL);                                       \
    STRCMP_EQUAL(__expected, str);                                      \
    free (str);

TEST_GROUP(Buflist)
{
    struct t_gui_buffer *buffers[4] = { NULL, NULL, NULL, NULL };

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
        run_cmd_quiet ("/mute /set buflist.look.add_newline off");
        run_cmd_quiet ("/mute /set buflist.format.buffer \"${name} \"");
        run_cmd_quiet ("/mute /set buflist.format.buffer_current "
                       "\"${name} \"");
    }

    void teardown ()
    {
        int i;

        for (i = 0; i < 4; i++)
        {
            if (buffers[i])
            {
                gui_buffer_close (buffers[i]);
                buffers[i] = NULL;
            }
        }
        run_cmd_quiet ("/mute /unset -mask buflist.*");
    }
};

/*
 * Test functions:
 *   buflist_buffer_get_irc_pointers
 */

TEST(Buflist, BufferGetIrcPointers)
{
    struct t_gui_buffer *ptr_server_buffer, *ptr_channel_buffer;
    struct t_hdata *ptr_hdata;
    void *ptr_server, *ptr_channel;

    /* Not an IRC buffer. */
    ptr_server = (void *)0x1;
    ptr_channel = (void *)0x1;
    buflist_buffer_get_irc_pointers (gui_buffers, &ptr_server, &ptr_channel);
    POINTERS_EQUAL(NULL, ptr_server);
    POINTERS_EQUAL(NULL, ptr_channel);

    if (!plugin_search ("irc"))
        return;

    run_cmd_quiet ("/mute /server add " BUFLIST_IRC_SERVER " "
                   "fake:127.0.0.1 -nicks=alice");
    run_cmd_quiet ("/mute /connect " BUFLIST_IRC_SERVER);
    run_cmd_quiet ("/command -buffer irc.server." BUFLIST_IRC_SERVER " irc "
                   "/server fakerecv \":server 001 alice\"");
    run_cmd_quiet ("/command -buffer irc.server." BUFLIST_IRC_SERVER " irc "
                   "/server fakerecv \":alice!user@host JOIN #test\"");
    ptr_server_buffer = gui_buffer_search_by_full_name (
        "irc.server." BUFLIST_IRC_SERVER);
    CHECK(ptr_server_buffer);
    ptr_channel_buffer = gui_buffer_search_by_full_name (
        "irc." BUFLIST_IRC_SERVER ".#test");
    CHECK(ptr_channel_buffer);

    ptr_hdata = hook_hdata_get (NULL, "irc_server");
    CHECK(ptr_hdata);

    /* Server buffer. */
    buflist_buffer_get_irc_pointers (ptr_server_buffer,
                                     &ptr_server, &ptr_channel);
    CHECK(ptr_server);
    STRCMP_EQUAL(BUFLIST_IRC_SERVER,
                 hdata_string (ptr_hdata, ptr_server, "name"));
    POINTERS_EQUAL(NULL, ptr_channel);

    /* Channel buffer. */
    buflist_buffer_get_irc_pointers (ptr_channel_buffer,
                                     &ptr_server, &ptr_channel);
    CHECK(ptr_server);
    CHECK(ptr_channel);
    STRCMP_EQUAL("#test",
                 hdata_string (hook_hdata_get (NULL, "irc_channel"),
                               ptr_channel, "name"));

    /* Channel not found. */
    gui_buffer_set (ptr_channel_buffer, "localvar_set_channel", "#unknown");
    buflist_buffer_get_irc_pointers (ptr_channel_buffer,
                                     &ptr_server, &ptr_channel);
    CHECK(ptr_server);
    POINTERS_EQUAL(NULL, ptr_channel);
    gui_buffer_set (ptr_channel_buffer, "localvar_set_channel", "#test");

    /* Server not found. */
    gui_buffer_set (ptr_channel_buffer, "localvar_set_server", "unknown");
    buflist_buffer_get_irc_pointers (ptr_channel_buffer,
                                     &ptr_server, &ptr_channel);
    POINTERS_EQUAL(NULL, ptr_server);
    POINTERS_EQUAL(NULL, ptr_channel);

    /* No server. */
    gui_buffer_set (ptr_channel_buffer, "localvar_del_server", "");
    buflist_buffer_get_irc_pointers (ptr_channel_buffer,
                                     &ptr_server, &ptr_channel);
    POINTERS_EQUAL(NULL, ptr_server);
    POINTERS_EQUAL(NULL, ptr_channel);
    gui_buffer_set (ptr_channel_buffer, "localvar_set_server",
                    BUFLIST_IRC_SERVER);

    run_cmd_quiet ("/mute /disconnect " BUFLIST_IRC_SERVER);
    run_cmd_quiet ("/mute /server del " BUFLIST_IRC_SERVER);
    run_cmd_quiet ("/mute /close irc." BUFLIST_IRC_SERVER ".#test");
}

/*
 * Test functions:
 *   buflist_compare_inactive_merged_buffers
 *   buflist_compare_buffers
 *   buflist_sort_buffers
 */

TEST(Buflist, SortMerged)
{
    char *str;

    buffers[0] = new_buffer ("b0");
    buffers[1] = new_buffer ("b1");
    buffers[2] = new_buffer ("b2");
    buffers[3] = new_buffer ("b3");

    /* Not merged: buffers sorted by number. */
    WEE_CHECK_BUFLIST("b0 b1 b2 b3 ");

    /* Merged buffers: the active one first. */
    gui_buffer_merge (buffers[1], buffers[0]);
    gui_buffer_merge (buffers[2], buffers[0]);
    gui_buffer_merge (buffers[3], buffers[0]);
    LONGS_EQUAL(buffers[0]->number, buffers[3]->number);
    gui_buffer_set_active_buffer (buffers[2]);
    LONGS_EQUAL(1, buffers[2]->active);

    /* Active buffer, then buffers after it, then buffers before it. */
    WEE_CHECK_BUFLIST("b2 b3 b0 b1 ");
    /*
     * The result is reversed by the sort on "-active": a positive value
     * means the first buffer is displayed first.
     */
    LONGS_EQUAL(0, buflist_compare_inactive_merged_buffers (buffers[3],
                                                            buffers[3]));
    LONGS_EQUAL(1, buflist_compare_inactive_merged_buffers (buffers[3],
                                                            buffers[0]));
    LONGS_EQUAL(-1, buflist_compare_inactive_merged_buffers (buffers[1],
                                                             buffers[3]));
    LONGS_EQUAL(1, buflist_compare_inactive_merged_buffers (buffers[2],
                                                            buffers[3]));

    gui_buffer_set_active_buffer (buffers[0]);
    WEE_CHECK_BUFLIST("b0 b1 b2 b3 ");

    gui_buffer_set_active_buffer (buffers[3]);
    WEE_CHECK_BUFLIST("b3 b0 b1 b2 ");

    /* Sort by number only. */
    run_cmd_quiet ("/mute /set buflist.look.sort number");
    WEE_CHECK_BUFLIST("b0 b1 b2 b3 ");
}

/*
 * Test functions:
 *   buflist_compare_buffers
 *   buflist_sort_buffers
 */

TEST(Buflist, SortFields)
{
    char *str;

    buffers[0] = new_buffer ("btest");
    buffers[1] = new_buffer ("Ctest");
    buffers[2] = new_buffer ("atest");

    /* Name: case-sensitive and case-insensitive, reverse order. */
    run_cmd_quiet ("/mute /set buflist.look.sort name");
    WEE_CHECK_BUFLIST("Ctest atest btest ");
    run_cmd_quiet ("/mute /set buflist.look.sort ~name");
    WEE_CHECK_BUFLIST("atest btest Ctest ");
    run_cmd_quiet ("/mute /set buflist.look.sort -~name");
    WEE_CHECK_BUFLIST("Ctest btest atest ");
    run_cmd_quiet ("/mute /set buflist.look.sort ~-name");
    WEE_CHECK_BUFLIST("Ctest btest atest ");
    run_cmd_quiet ("/mute /set buflist.look.sort --name");
    WEE_CHECK_BUFLIST("Ctest atest btest ");

    /* Hotlist priority: buffers in hotlist first. */
    run_cmd_quiet ("/mute /set buflist.look.sort "
                   "-hotlist.priority,~name");
    WEE_CHECK_BUFLIST("atest btest Ctest ");
    gui_hotlist_add (buffers[1], GUI_HOTLIST_MESSAGE, NULL, 0);
    WEE_CHECK_BUFLIST("Ctest atest btest ");
    gui_hotlist_add (buffers[0], GUI_HOTLIST_HIGHLIGHT, NULL, 0);
    WEE_CHECK_BUFLIST("btest Ctest atest ");
    gui_hotlist_add (buffers[2], GUI_HOTLIST_MESSAGE, NULL, 0);
    WEE_CHECK_BUFLIST("btest atest Ctest ");
    gui_hotlist_remove_buffer (buffers[0], 1);
    gui_hotlist_remove_buffer (buffers[1], 1);
    gui_hotlist_remove_buffer (buffers[2], 1);

    /* IRC fields on non-IRC buffers: no effect. */
    run_cmd_quiet ("/mute /set buflist.look.sort "
                   "irc_server.name,irc_channel.name,~name");
    WEE_CHECK_BUFLIST("atest btest Ctest ");

    /* Sort for a specific bar item. */
    run_cmd_quiet ("/mute /set buflist.look.sort "
                   "\"${if:${bar_item.name}==buflist?-~name:~name}\"");
    WEE_CHECK_BUFLIST("Ctest btest atest ");
}

/*
 * Test functions:
 *   buflist_compare_buffers (IRC fields)
 */

TEST(Buflist, SortIrc)
{
    struct t_gui_buffer *ptr_buffer_b, *ptr_buffer_a;
    char *str;

    if (!plugin_search ("irc"))
        return;

    run_cmd_quiet ("/mute /server add " BUFLIST_IRC_SERVER " "
                   "fake:127.0.0.1 -nicks=alice");
    run_cmd_quiet ("/mute /connect " BUFLIST_IRC_SERVER);
    run_cmd_quiet ("/command -buffer irc.server." BUFLIST_IRC_SERVER " irc "
                   "/server fakerecv \":server 001 alice\"");
    run_cmd_quiet ("/command -buffer irc.server." BUFLIST_IRC_SERVER " irc "
                   "/server fakerecv \":alice!user@host JOIN #b\"");
    run_cmd_quiet ("/command -buffer irc.server." BUFLIST_IRC_SERVER " irc "
                   "/server fakerecv \":alice!user@host JOIN #a\"");
    ptr_buffer_b = gui_buffer_search_by_full_name (
        "irc." BUFLIST_IRC_SERVER ".#b");
    CHECK(ptr_buffer_b);
    ptr_buffer_a = gui_buffer_search_by_full_name (
        "irc." BUFLIST_IRC_SERVER ".#a");
    CHECK(ptr_buffer_a);
    gui_buffer_set (ptr_buffer_b, "localvar_set_buflist_test", "1");
    gui_buffer_set (ptr_buffer_a, "localvar_set_buflist_test", "1");

    /* Sort by number. */
    run_cmd_quiet ("/mute /set buflist.look.sort number");
    WEE_CHECK_BUFLIST("#b #a ");

    /* Sort by IRC channel name. */
    run_cmd_quiet ("/mute /set buflist.look.sort irc_channel.name");
    WEE_CHECK_BUFLIST("#a #b ");
    run_cmd_quiet ("/mute /set buflist.look.sort -irc_channel.name");
    WEE_CHECK_BUFLIST("#b #a ");

    /* Sort by IRC server name (same server), then by number. */
    run_cmd_quiet ("/mute /set buflist.look.sort irc_server.name,-number");
    WEE_CHECK_BUFLIST("#a #b ");

    run_cmd_quiet ("/mute /disconnect " BUFLIST_IRC_SERVER);
    run_cmd_quiet ("/mute /server del " BUFLIST_IRC_SERVER);
    run_cmd_quiet ("/mute /close irc." BUFLIST_IRC_SERVER ".#a");
    run_cmd_quiet ("/mute /close irc." BUFLIST_IRC_SERVER ".#b");
}
