/*
 * SPDX-FileCopyrightText: 2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* Test buflist info and infolists */

#include "CppUTest/TestHarness.h"

#include "tests.h"

extern "C"
{
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "src/core/core-infolist.h"
#include "src/core/hook/hook-info.h"
#include "src/core/hook/hook-infolist.h"
#include "src/gui/gui-buffer.h"
#include "src/gui/gui-window.h"
#include "src/plugins/weechat-plugin.h"
#include "src/plugins/buflist/buflist.h"
#include "src/plugins/buflist/buflist-bar-item.h"

extern int buflist_buffer_add_to_infolist (struct t_infolist *infolist,
                                           struct t_gui_buffer *buffer);
extern char *buflist_bar_item_buflist_cb (const void *pointer, void *data,
                                          struct t_gui_bar_item *item,
                                          struct t_gui_window *window,
                                          struct t_gui_buffer *buffer,
                                          struct t_hashtable *extra_info);
}

TEST_GROUP(BuflistInfo)
{
    struct t_gui_buffer *buffer1 = NULL, *buffer2 = NULL;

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

    /* Build the list of buffers displayed in a bar item. */
    void build_list (int index)
    {
        char *str;

        str = buflist_bar_item_buflist_cb (
            (const void *)((unsigned long)index), NULL,
            buflist_bar_item_buflist[index], gui_windows, NULL, NULL);
        free (str);
    }

    void setup ()
    {
        run_cmd_quiet ("/mute /set buflist.look.display_conditions "
                       "\"${buffer.local_variables.buflist_test}\"");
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
        build_list (0);
        build_list (1);
    }
};

/*
 * Test functions:
 *   buflist_info_info_buflist_bar_items_count_cb
 */

TEST(BuflistInfo, InfoBarItemsCount)
{
    char *str;

    str = hook_info_get (NULL, "buflist_bar_items_count", NULL);
    STRCMP_EQUAL("5", str);
    free (str);
}

/*
 * Test functions:
 *   buflist_buffer_add_to_infolist
 */

TEST(BuflistInfo, BufferAddToInfolist)
{
    struct t_infolist *infolist;

    infolist = infolist_new (NULL);
    CHECK(infolist);

    LONGS_EQUAL(0, buflist_buffer_add_to_infolist (NULL, NULL));
    LONGS_EQUAL(0, buflist_buffer_add_to_infolist (infolist, NULL));
    LONGS_EQUAL(0, buflist_buffer_add_to_infolist (NULL, buffer1));

    LONGS_EQUAL(1, buflist_buffer_add_to_infolist (infolist, buffer1));
    CHECK(infolist_next (infolist));
    POINTERS_EQUAL(buffer1, infolist_pointer (infolist, "buffer"));
    POINTERS_EQUAL(NULL, infolist_next (infolist));

    infolist_free (infolist);
}

/*
 * Test functions:
 *   buflist_info_infolist_buflist_cb
 */

TEST(BuflistInfo, InfolistBuflist)
{
    struct t_infolist *infolist;

    /* Invalid bar item. */
    POINTERS_EQUAL(NULL, hook_infolist_get (NULL, "buflist", NULL, "xxx"));

    /* Bar item not used: no list of buffers. */
    build_list (0);
    POINTERS_EQUAL(NULL,
                   hook_infolist_get (NULL, "buflist", NULL, "buflist5"));

    /* Default bar item ("buflist"). */
    infolist = hook_infolist_get (NULL, "buflist", NULL, NULL);
    CHECK(infolist);
    CHECK(infolist_next (infolist));
    POINTERS_EQUAL(buffer1, infolist_pointer (infolist, "buffer"));
    CHECK(infolist_next (infolist));
    POINTERS_EQUAL(buffer2, infolist_pointer (infolist, "buffer"));
    POINTERS_EQUAL(NULL, infolist_next (infolist));
    infolist_free (infolist);

    /* Bar item "buflist2". */
    run_cmd_quiet ("/mute /set buflist.look.use_items 2");
    run_cmd_quiet ("/mute /set buflist.look.sort -number");
    build_list (1);
    infolist = hook_infolist_get (NULL, "buflist", NULL, "buflist2");
    CHECK(infolist);
    CHECK(infolist_next (infolist));
    POINTERS_EQUAL(buffer2, infolist_pointer (infolist, "buffer"));
    CHECK(infolist_next (infolist));
    POINTERS_EQUAL(buffer1, infolist_pointer (infolist, "buffer"));
    POINTERS_EQUAL(NULL, infolist_next (infolist));
    infolist_free (infolist);

    /* Buffer closed after the list was built: not in infolist. */
    gui_buffer_close (buffer1);
    infolist = hook_infolist_get (NULL, "buflist", NULL, "buflist");
    CHECK(infolist);
    CHECK(infolist_next (infolist));
    POINTERS_EQUAL(buffer2, infolist_pointer (infolist, "buffer"));
    POINTERS_EQUAL(NULL, infolist_next (infolist));
    infolist_free (infolist);
    buffer1 = new_buffer ("test1");
}
