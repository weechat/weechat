/*
 * SPDX-FileCopyrightText: 2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* Test relay WeeChat protocol (nicklist) */

#include "CppUTest/TestHarness.h"

extern "C"
{
#include <stdlib.h>
#include <string.h>
#include "src/gui/gui-buffer.h"
#include "src/gui/gui-nicklist.h"
#include "src/plugins/relay/weechat/relay-weechat-nicklist.h"

extern void relay_weechat_nicklist_item_free (struct t_relay_weechat_nicklist_item *item);
}

#define TEST_BUFFER_NAME "test"

TEST_GROUP(RelayWeechatNicklist)
{
    struct t_gui_buffer *buffer = NULL;
    struct t_gui_nick_group *group1 = NULL, *group2 = NULL;
    struct t_gui_nick *nick1 = NULL, *nick2 = NULL;

    void setup ()
    {
        buffer = gui_buffer_new (NULL, TEST_BUFFER_NAME,
                                 NULL, NULL, NULL,
                                 NULL, NULL, NULL);
        group1 = gui_nicklist_add_group (buffer, NULL, "group1", "blue", 1);
        group2 = gui_nicklist_add_group (buffer, group1, "group2", NULL, 0);
        nick1 = gui_nicklist_add_nick (buffer, group1, "nick1", "green",
                                       "@", "lightgreen", 1);
        nick2 = gui_nicklist_add_nick (buffer, group2, "nick2", NULL,
                                       NULL, NULL, 0);
    }

    void teardown ()
    {
        gui_buffer_close (buffer);
        buffer = NULL;
    }
};

/*
 * Test functions:
 *   relay_weechat_nicklist_new
 *   relay_weechat_nicklist_free
 */

TEST(RelayWeechatNicklist, NewFree)
{
    struct t_relay_weechat_nicklist *nicklist;

    /* No crash with NULL. */
    relay_weechat_nicklist_free (NULL);

    nicklist = relay_weechat_nicklist_new ();
    CHECK(nicklist);
    LONGS_EQUAL(0, nicklist->nicklist_count);
    LONGS_EQUAL(0, nicklist->items_count);
    POINTERS_EQUAL(NULL, nicklist->items);
    relay_weechat_nicklist_free (nicklist);
}

/*
 * Test functions:
 *   relay_weechat_nicklist_add_item
 *   relay_weechat_nicklist_item_free
 */

TEST(RelayWeechatNicklist, AddItem)
{
    struct t_relay_weechat_nicklist *nicklist;
    struct t_relay_weechat_nicklist_item *ptr_item;

    CHECK(buffer);
    CHECK(group1);
    CHECK(group2);
    CHECK(nick1);
    CHECK(nick2);

    /* No crash with NULL. */
    relay_weechat_nicklist_item_free (NULL);

    nicklist = relay_weechat_nicklist_new ();
    CHECK(nicklist);

    /* Group (visible, with color). */
    relay_weechat_nicklist_add_item (nicklist,
                                     RELAY_WEECHAT_NICKLIST_DIFF_PARENT,
                                     group1, NULL);
    LONGS_EQUAL(1, nicklist->items_count);
    ptr_item = &(nicklist->items[0]);
    POINTERS_EQUAL(group1, ptr_item->pointer);
    BYTES_EQUAL(RELAY_WEECHAT_NICKLIST_DIFF_PARENT, ptr_item->diff);
    BYTES_EQUAL(1, ptr_item->group);
    BYTES_EQUAL(1, ptr_item->visible);
    LONGS_EQUAL(group1->level, ptr_item->level);
    STRCMP_EQUAL("group1", ptr_item->name);
    STRCMP_EQUAL("blue", ptr_item->color);
    POINTERS_EQUAL(NULL, ptr_item->prefix);
    POINTERS_EQUAL(NULL, ptr_item->prefix_color);

    /* Nick (visible, with color and prefix). */
    relay_weechat_nicklist_add_item (nicklist,
                                     RELAY_WEECHAT_NICKLIST_DIFF_ADDED,
                                     NULL, nick1);
    LONGS_EQUAL(2, nicklist->items_count);
    ptr_item = &(nicklist->items[1]);
    POINTERS_EQUAL(nick1, ptr_item->pointer);
    BYTES_EQUAL(RELAY_WEECHAT_NICKLIST_DIFF_ADDED, ptr_item->diff);
    BYTES_EQUAL(0, ptr_item->group);
    BYTES_EQUAL(1, ptr_item->visible);
    LONGS_EQUAL(0, ptr_item->level);
    STRCMP_EQUAL("nick1", ptr_item->name);
    STRCMP_EQUAL("green", ptr_item->color);
    STRCMP_EQUAL("@", ptr_item->prefix);
    STRCMP_EQUAL("lightgreen", ptr_item->prefix_color);

    /* Same parent group again: not added. */
    relay_weechat_nicklist_add_item (nicklist,
                                     RELAY_WEECHAT_NICKLIST_DIFF_PARENT,
                                     group1, NULL);
    LONGS_EQUAL(2, nicklist->items_count);

    /* Group (not visible, without color). */
    relay_weechat_nicklist_add_item (nicklist,
                                     RELAY_WEECHAT_NICKLIST_DIFF_CHANGED,
                                     group2, NULL);
    LONGS_EQUAL(3, nicklist->items_count);
    ptr_item = &(nicklist->items[2]);
    POINTERS_EQUAL(group2, ptr_item->pointer);
    BYTES_EQUAL(RELAY_WEECHAT_NICKLIST_DIFF_CHANGED, ptr_item->diff);
    BYTES_EQUAL(1, ptr_item->group);
    BYTES_EQUAL(0, ptr_item->visible);
    LONGS_EQUAL(group2->level, ptr_item->level);
    CHECK(group2->level > group1->level);
    STRCMP_EQUAL("group2", ptr_item->name);
    POINTERS_EQUAL(NULL, ptr_item->color);

    /* Same parent group, but not the last parent group: not added. */
    relay_weechat_nicklist_add_item (nicklist,
                                     RELAY_WEECHAT_NICKLIST_DIFF_PARENT,
                                     group1, NULL);
    LONGS_EQUAL(3, nicklist->items_count);

    /* Another parent group: added. */
    relay_weechat_nicklist_add_item (nicklist,
                                     RELAY_WEECHAT_NICKLIST_DIFF_PARENT,
                                     group2, NULL);
    LONGS_EQUAL(4, nicklist->items_count);
    POINTERS_EQUAL(group2, nicklist->items[3].pointer);

    /* Back to the first parent group: added. */
    relay_weechat_nicklist_add_item (nicklist,
                                     RELAY_WEECHAT_NICKLIST_DIFF_PARENT,
                                     group1, NULL);
    LONGS_EQUAL(5, nicklist->items_count);
    POINTERS_EQUAL(group1, nicklist->items[4].pointer);

    /* Nick (not visible, without color and prefix). */
    relay_weechat_nicklist_add_item (nicklist,
                                     RELAY_WEECHAT_NICKLIST_DIFF_REMOVED,
                                     NULL, nick2);
    LONGS_EQUAL(6, nicklist->items_count);
    ptr_item = &(nicklist->items[5]);
    POINTERS_EQUAL(nick2, ptr_item->pointer);
    BYTES_EQUAL(RELAY_WEECHAT_NICKLIST_DIFF_REMOVED, ptr_item->diff);
    BYTES_EQUAL(0, ptr_item->group);
    BYTES_EQUAL(0, ptr_item->visible);
    STRCMP_EQUAL("nick2", ptr_item->name);
    POINTERS_EQUAL(NULL, ptr_item->color);
    POINTERS_EQUAL(NULL, ptr_item->prefix);
    POINTERS_EQUAL(NULL, ptr_item->prefix_color);

    relay_weechat_nicklist_free (nicklist);
}
