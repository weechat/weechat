/*
 * SPDX-FileCopyrightText: 2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* Test IRC modelist functions */

#include "CppUTest/TestHarness.h"

#include "tests.h"

extern "C"
{
#include <string.h>
#include <time.h>
#include "src/core/core-hdata.h"
#include "src/core/core-infolist.h"
#include "src/core/hook/hook-hdata.h"
#include "src/plugins/irc/irc-channel.h"
#include "src/plugins/irc/irc-modelist.h"
}

TEST_GROUP(IrcModelist)
{
    struct t_irc_channel channel;

    void setup ()
    {
        memset (&channel, 0, sizeof (channel));
    }

    void teardown ()
    {
        irc_modelist_free_all (&channel);
    }
};

/*
 * Test functions:
 *   irc_modelist_valid
 *   irc_modelist_search
 *   irc_modelist_new
 *   irc_modelist_free
 *   irc_modelist_free_all
 */

TEST(IrcModelist, New)
{
    struct t_irc_modelist *modelist_b, *modelist_e, *modelist_i;
    struct t_irc_modelist modelist_other;

    POINTERS_EQUAL(NULL, irc_modelist_search (NULL, 'b'));
    POINTERS_EQUAL(NULL, irc_modelist_search (&channel, 'b'));
    LONGS_EQUAL(0, irc_modelist_valid (NULL, NULL));
    LONGS_EQUAL(0, irc_modelist_valid (&channel, NULL));

    modelist_b = irc_modelist_new (&channel, 'b');
    CHECK(modelist_b);
    LONGS_EQUAL('b', modelist_b->type);
    LONGS_EQUAL(IRC_MODELIST_STATE_EMPTY, modelist_b->state);
    POINTERS_EQUAL(NULL, modelist_b->items);
    POINTERS_EQUAL(NULL, modelist_b->last_item);
    POINTERS_EQUAL(NULL, modelist_b->prev_modelist);
    POINTERS_EQUAL(NULL, modelist_b->next_modelist);
    POINTERS_EQUAL(modelist_b, channel.modelists);
    POINTERS_EQUAL(modelist_b, channel.last_modelist);

    modelist_e = irc_modelist_new (&channel, 'e');
    CHECK(modelist_e);
    modelist_i = irc_modelist_new (&channel, 'I');
    CHECK(modelist_i);
    POINTERS_EQUAL(modelist_b, channel.modelists);
    POINTERS_EQUAL(modelist_i, channel.last_modelist);
    POINTERS_EQUAL(modelist_e, modelist_b->next_modelist);
    POINTERS_EQUAL(modelist_b, modelist_e->prev_modelist);
    POINTERS_EQUAL(modelist_i, modelist_e->next_modelist);
    POINTERS_EQUAL(modelist_e, modelist_i->prev_modelist);

    /* Search. */
    POINTERS_EQUAL(modelist_b, irc_modelist_search (&channel, 'b'));
    POINTERS_EQUAL(modelist_e, irc_modelist_search (&channel, 'e'));
    POINTERS_EQUAL(modelist_i, irc_modelist_search (&channel, 'I'));
    POINTERS_EQUAL(NULL, irc_modelist_search (&channel, 'i'));
    POINTERS_EQUAL(NULL, irc_modelist_search (&channel, 'q'));

    /* Valid. */
    LONGS_EQUAL(0, irc_modelist_valid (NULL, modelist_b));
    LONGS_EQUAL(1, irc_modelist_valid (&channel, modelist_b));
    LONGS_EQUAL(1, irc_modelist_valid (&channel, modelist_e));
    LONGS_EQUAL(1, irc_modelist_valid (&channel, modelist_i));
    LONGS_EQUAL(0, irc_modelist_valid (&channel, &modelist_other));

    /* Free invalid arguments: nothing done. */
    irc_modelist_free (NULL, modelist_b);
    irc_modelist_free (&channel, NULL);
    POINTERS_EQUAL(modelist_b, channel.modelists);

    /* Free modelist in the middle of list. */
    irc_modelist_free (&channel, modelist_e);
    POINTERS_EQUAL(modelist_b, channel.modelists);
    POINTERS_EQUAL(modelist_i, channel.last_modelist);
    POINTERS_EQUAL(modelist_i, modelist_b->next_modelist);
    POINTERS_EQUAL(modelist_b, modelist_i->prev_modelist);
    POINTERS_EQUAL(NULL, irc_modelist_search (&channel, 'e'));

    /* Free last modelist. */
    irc_modelist_free (&channel, modelist_i);
    POINTERS_EQUAL(modelist_b, channel.modelists);
    POINTERS_EQUAL(modelist_b, channel.last_modelist);
    POINTERS_EQUAL(NULL, modelist_b->next_modelist);

    /* Free first modelist. */
    modelist_e = irc_modelist_new (&channel, 'e');
    CHECK(modelist_e);
    irc_modelist_free (&channel, modelist_b);
    POINTERS_EQUAL(modelist_e, channel.modelists);
    POINTERS_EQUAL(modelist_e, channel.last_modelist);
    POINTERS_EQUAL(NULL, modelist_e->prev_modelist);

    /* Free all modelists (with items). */
    CHECK(irc_modelist_new (&channel, 'b'));
    CHECK(irc_modelist_item_new (modelist_e, "mask1", "setter1", 0));
    CHECK(irc_modelist_item_new (modelist_e, "mask2", NULL, 0));
    irc_modelist_free_all (&channel);
    POINTERS_EQUAL(NULL, channel.modelists);
    POINTERS_EQUAL(NULL, channel.last_modelist);
}

/*
 * Test functions:
 *   irc_modelist_item_valid
 *   irc_modelist_item_search_mask
 *   irc_modelist_item_search_number
 *   irc_modelist_item_new
 *   irc_modelist_item_free
 *   irc_modelist_item_free_all
 */

TEST(IrcModelist, Item)
{
    struct t_irc_modelist *modelist;
    struct t_irc_modelist_item *item1, *item2, *item3, item_other;

    modelist = irc_modelist_new (&channel, 'b');
    CHECK(modelist);

    POINTERS_EQUAL(NULL, irc_modelist_item_new (modelist, NULL, NULL, 0));
    LONGS_EQUAL(IRC_MODELIST_STATE_EMPTY, modelist->state);

    /* Add items. */
    item1 = irc_modelist_item_new (modelist, "nick1!*@*", "alice",
                                   1700000000);
    CHECK(item1);
    LONGS_EQUAL(0, item1->number);
    STRCMP_EQUAL("nick1!*@*", item1->mask);
    STRCMP_EQUAL("alice", item1->setter);
    LONGS_EQUAL(1700000000, item1->datetime);
    POINTERS_EQUAL(NULL, item1->prev_item);
    POINTERS_EQUAL(NULL, item1->next_item);
    POINTERS_EQUAL(item1, modelist->items);
    POINTERS_EQUAL(item1, modelist->last_item);
    LONGS_EQUAL(IRC_MODELIST_STATE_MODIFIED, modelist->state);

    item2 = irc_modelist_item_new (modelist, "nick2!*@*", NULL, 0);
    CHECK(item2);
    LONGS_EQUAL(1, item2->number);
    STRCMP_EQUAL("nick2!*@*", item2->mask);
    POINTERS_EQUAL(NULL, item2->setter);
    LONGS_EQUAL(0, item2->datetime);

    item3 = irc_modelist_item_new (modelist, "*!*@host3", "bob", 0);
    CHECK(item3);
    LONGS_EQUAL(2, item3->number);
    POINTERS_EQUAL(item1, modelist->items);
    POINTERS_EQUAL(item3, modelist->last_item);
    POINTERS_EQUAL(item2, item1->next_item);
    POINTERS_EQUAL(item1, item2->prev_item);
    POINTERS_EQUAL(item3, item2->next_item);
    POINTERS_EQUAL(item2, item3->prev_item);

    /* Valid. */
    LONGS_EQUAL(0, irc_modelist_item_valid (NULL, NULL));
    LONGS_EQUAL(0, irc_modelist_item_valid (NULL, item1));
    LONGS_EQUAL(0, irc_modelist_item_valid (modelist, NULL));
    LONGS_EQUAL(1, irc_modelist_item_valid (modelist, item1));
    LONGS_EQUAL(1, irc_modelist_item_valid (modelist, item2));
    LONGS_EQUAL(1, irc_modelist_item_valid (modelist, item3));
    LONGS_EQUAL(0, irc_modelist_item_valid (modelist, &item_other));

    /* Search by mask (case sensitive). */
    POINTERS_EQUAL(NULL, irc_modelist_item_search_mask (NULL, "nick1!*@*"));
    POINTERS_EQUAL(NULL, irc_modelist_item_search_mask (modelist, NULL));
    POINTERS_EQUAL(NULL, irc_modelist_item_search_mask (modelist, ""));
    POINTERS_EQUAL(NULL, irc_modelist_item_search_mask (modelist, "nick1"));
    POINTERS_EQUAL(NULL,
                   irc_modelist_item_search_mask (modelist, "NICK1!*@*"));
    POINTERS_EQUAL(item1,
                   irc_modelist_item_search_mask (modelist, "nick1!*@*"));
    POINTERS_EQUAL(item2,
                   irc_modelist_item_search_mask (modelist, "nick2!*@*"));
    POINTERS_EQUAL(item3,
                   irc_modelist_item_search_mask (modelist, "*!*@host3"));

    /* Search by number. */
    POINTERS_EQUAL(NULL, irc_modelist_item_search_number (NULL, 0));
    POINTERS_EQUAL(NULL, irc_modelist_item_search_number (modelist, -1));
    POINTERS_EQUAL(NULL, irc_modelist_item_search_number (modelist, 3));
    POINTERS_EQUAL(item1, irc_modelist_item_search_number (modelist, 0));
    POINTERS_EQUAL(item2, irc_modelist_item_search_number (modelist, 1));
    POINTERS_EQUAL(item3, irc_modelist_item_search_number (modelist, 2));

    /* Free invalid arguments: nothing done. */
    irc_modelist_item_free (NULL, item1);
    irc_modelist_item_free (modelist, NULL);
    POINTERS_EQUAL(item1, modelist->items);

    /* Free item in the middle of list: state becomes "modified". */
    modelist->state = IRC_MODELIST_STATE_RECEIVED;
    irc_modelist_item_free (modelist, item2);
    LONGS_EQUAL(IRC_MODELIST_STATE_MODIFIED, modelist->state);
    POINTERS_EQUAL(item1, modelist->items);
    POINTERS_EQUAL(item3, modelist->last_item);
    POINTERS_EQUAL(item3, item1->next_item);
    POINTERS_EQUAL(item1, item3->prev_item);
    POINTERS_EQUAL(NULL, irc_modelist_item_search_number (modelist, 1));

    /* New item after the last one. */
    item2 = irc_modelist_item_new (modelist, "nick4!*@*", NULL, 0);
    CHECK(item2);
    LONGS_EQUAL(3, item2->number);

    /* Free last item. */
    irc_modelist_item_free (modelist, item2);
    POINTERS_EQUAL(item3, modelist->last_item);
    POINTERS_EQUAL(NULL, item3->next_item);

    /* Free first item. */
    irc_modelist_item_free (modelist, item1);
    POINTERS_EQUAL(item3, modelist->items);
    POINTERS_EQUAL(item3, modelist->last_item);
    POINTERS_EQUAL(NULL, item3->prev_item);

    /* Free all items. */
    CHECK(irc_modelist_item_new (modelist, "nick5!*@*", NULL, 0));
    irc_modelist_item_free_all (modelist);
    POINTERS_EQUAL(NULL, modelist->items);
    POINTERS_EQUAL(NULL, modelist->last_item);
    LONGS_EQUAL(IRC_MODELIST_STATE_EMPTY, modelist->state);
}

/*
 * Test functions:
 *   irc_modelist_item_new
 *   irc_modelist_item_free
 */

TEST(IrcModelist, ItemState)
{
    struct t_irc_modelist *modelist;
    struct t_irc_modelist_item *item;

    modelist = irc_modelist_new (&channel, 'b');
    CHECK(modelist);

    /* State "receiving": unchanged by add/free of items. */
    modelist->state = IRC_MODELIST_STATE_RECEIVING;
    item = irc_modelist_item_new (modelist, "nick1!*@*", NULL, 0);
    CHECK(item);
    LONGS_EQUAL(IRC_MODELIST_STATE_RECEIVING, modelist->state);
    irc_modelist_item_free (modelist, item);
    LONGS_EQUAL(IRC_MODELIST_STATE_RECEIVING, modelist->state);

    /* State "received": becomes "modified" on add. */
    modelist->state = IRC_MODELIST_STATE_RECEIVED;
    item = irc_modelist_item_new (modelist, "nick1!*@*", NULL, 0);
    CHECK(item);
    LONGS_EQUAL(IRC_MODELIST_STATE_MODIFIED, modelist->state);

    /* State "modified": unchanged by add/free of items. */
    CHECK(irc_modelist_item_new (modelist, "nick2!*@*", NULL, 0));
    LONGS_EQUAL(IRC_MODELIST_STATE_MODIFIED, modelist->state);
    irc_modelist_item_free (modelist, item);
    LONGS_EQUAL(IRC_MODELIST_STATE_MODIFIED, modelist->state);
}

/*
 * Test functions:
 *   irc_modelist_hdata_item_cb
 *   irc_modelist_hdata_modelist_cb
 */

TEST(IrcModelist, Hdata)
{
    struct t_irc_modelist *modelist;
    struct t_irc_modelist_item *item1, *item2;
    struct t_hdata *hdata_modelist, *hdata_item;

    modelist = irc_modelist_new (&channel, 'b');
    CHECK(modelist);
    item1 = irc_modelist_item_new (modelist, "nick1!*@*", "alice",
                                   1700000000);
    CHECK(item1);
    item2 = irc_modelist_item_new (modelist, "nick2!*@*", NULL, 0);
    CHECK(item2);

    hdata_modelist = hook_hdata_get (NULL, "irc_modelist");
    CHECK(hdata_modelist);
    hdata_item = hook_hdata_get (NULL, "irc_modelist_item");
    CHECK(hdata_item);

    LONGS_EQUAL('b', hdata_char (hdata_modelist, modelist, "type"));
    LONGS_EQUAL(IRC_MODELIST_STATE_MODIFIED,
                hdata_integer (hdata_modelist, modelist, "state"));
    POINTERS_EQUAL(item1, hdata_pointer (hdata_modelist, modelist, "items"));
    POINTERS_EQUAL(item2,
                   hdata_pointer (hdata_modelist, modelist, "last_item"));
    POINTERS_EQUAL(NULL,
                   hdata_pointer (hdata_modelist, modelist, "prev_modelist"));
    POINTERS_EQUAL(NULL,
                   hdata_pointer (hdata_modelist, modelist, "next_modelist"));

    LONGS_EQUAL(0, hdata_integer (hdata_item, item1, "number"));
    STRCMP_EQUAL("nick1!*@*", hdata_string (hdata_item, item1, "mask"));
    STRCMP_EQUAL("alice", hdata_string (hdata_item, item1, "setter"));
    LONGS_EQUAL(1700000000, hdata_time (hdata_item, item1, "datetime"));
    POINTERS_EQUAL(NULL, hdata_pointer (hdata_item, item1, "prev_item"));
    POINTERS_EQUAL(item2, hdata_pointer (hdata_item, item1, "next_item"));
    LONGS_EQUAL(1, hdata_integer (hdata_item, item2, "number"));
    POINTERS_EQUAL(NULL, hdata_string (hdata_item, item2, "setter"));
    POINTERS_EQUAL(item1, hdata_pointer (hdata_item, item2, "prev_item"));
}

/*
 * Test functions:
 *   irc_modelist_item_add_to_infolist
 *   irc_modelist_add_to_infolist
 */

TEST(IrcModelist, AddToInfolist)
{
    struct t_irc_modelist *modelist;
    struct t_irc_modelist_item *item;
    struct t_infolist *infolist;

    modelist = irc_modelist_new (&channel, 'e');
    CHECK(modelist);
    item = irc_modelist_item_new (modelist, "nick1!*@*", "alice",
                                  1700000000);
    CHECK(item);

    infolist = infolist_new (NULL);
    CHECK(infolist);

    LONGS_EQUAL(0, irc_modelist_add_to_infolist (NULL, NULL));
    LONGS_EQUAL(0, irc_modelist_add_to_infolist (NULL, modelist));
    LONGS_EQUAL(0, irc_modelist_add_to_infolist (infolist, NULL));
    LONGS_EQUAL(0, irc_modelist_item_add_to_infolist (NULL, NULL));
    LONGS_EQUAL(0, irc_modelist_item_add_to_infolist (NULL, item));
    LONGS_EQUAL(0, irc_modelist_item_add_to_infolist (infolist, NULL));

    LONGS_EQUAL(1, irc_modelist_add_to_infolist (infolist, modelist));
    LONGS_EQUAL(1, irc_modelist_item_add_to_infolist (infolist, item));

    CHECK(infolist_next (infolist));
    STRCMP_EQUAL("e", infolist_string (infolist, "type"));
    LONGS_EQUAL(IRC_MODELIST_STATE_MODIFIED,
                infolist_integer (infolist, "state"));

    CHECK(infolist_next (infolist));
    LONGS_EQUAL(0, infolist_integer (infolist, "number"));
    STRCMP_EQUAL("nick1!*@*", infolist_string (infolist, "mask"));
    STRCMP_EQUAL("alice", infolist_string (infolist, "setter"));
    LONGS_EQUAL(1700000000, infolist_time (infolist, "datetime"));

    POINTERS_EQUAL(NULL, infolist_next (infolist));

    infolist_free (infolist);
}

/*
 * Test functions:
 *   irc_modelist_item_print_log
 *   irc_modelist_print_log
 */

TEST(IrcModelist, PrintLog)
{
    struct t_irc_modelist *modelist;

    modelist = irc_modelist_new (&channel, 'b');
    CHECK(modelist);
    CHECK(irc_modelist_item_new (modelist, "nick1!*@*", "alice", 0));
    CHECK(irc_modelist_item_new (modelist, "nick2!*@*", NULL, 0));

    /* Only check that it does not crash. */
    irc_modelist_print_log (modelist);
}
