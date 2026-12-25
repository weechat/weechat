/*
 * SPDX-FileCopyrightText: 2019-2026 Sébastien Helleu <flashcode@flashtux.org>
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
 * along with WeeChat.  If not, see <http://www.gnu.org/licenses/>.
 */

/* Test IRC channel functions */

#include "CppUTest/TestHarness.h"

#include "tests.h"

extern "C"
{
#include <string.h>
#include "src/core/core-arraylist.h"
#include "src/gui/gui-buffer.h"
#include "src/plugins/irc/irc-channel.h"
#include "src/plugins/irc/irc-server.h"
extern struct t_arraylist *irc_channel_get_list_private (struct t_irc_server *server,
                                                         const char *nickname);
}

TEST_GROUP(IrcChannel)
{
};

/*
 * Test functions:
 *   irc_channel_get_list_private
 */

TEST(IrcChannel, GetListPrivate)
{
    struct t_irc_server *server;
    struct t_irc_channel *channel, *private1, *private2;
    struct t_arraylist *list;

    run_cmd_quiet ("/mute /server add test_list fake:127.0.0.1");
    run_cmd_quiet ("/connect test_list");

    server = irc_server_search ("test_list");
    CHECK(server);

    channel = irc_channel_new (server, IRC_CHANNEL_TYPE_CHANNEL, "#test", 0, 0);
    CHECK(channel);
    private1 = irc_channel_new (server, IRC_CHANNEL_TYPE_PRIVATE, "alice", 0, 0);
    CHECK(private1);
    private2 = irc_channel_new (server, IRC_CHANNEL_TYPE_PRIVATE, "bob", 0, 0);
    CHECK(private2);

    POINTERS_EQUAL(NULL, irc_channel_get_list_private (NULL, "bob"));
    POINTERS_EQUAL(NULL, irc_channel_get_list_private (server, NULL));

    list = irc_channel_get_list_private (server, "BOB");
    CHECK(list);
    LONGS_EQUAL(1, arraylist_size (list));
    POINTERS_EQUAL(private2, arraylist_get (list, 0));
    arraylist_free (list);

    /* unknown nick or name of a channel */
    list = irc_channel_get_list_private (server, "carol");
    CHECK(list);
    LONGS_EQUAL(0, arraylist_size (list));
    arraylist_free (list);
    list = irc_channel_get_list_private (server, "#test");
    CHECK(list);
    LONGS_EQUAL(0, arraylist_size (list));
    arraylist_free (list);

    while (server->channels)
    {
        gui_buffer_close (server->channels->buffer);
    }

    run_cmd_quiet ("/mute /disconnect test_list");
    run_cmd_quiet ("/mute /server del test_list");
}

/*
 * Test functions:
 *   irc_channel_valid
 */

TEST(IrcChannel, Valid)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_channel_is_channel
 */

TEST(IrcChannel, IsChannel)
{
    struct t_irc_server *server;

    /* no server, default chantypes = "#&+!" */

    /* empty channel */
    LONGS_EQUAL(0, irc_channel_is_channel (NULL, NULL));
    LONGS_EQUAL(0, irc_channel_is_channel (NULL, ""));

    /* not a channel */
    LONGS_EQUAL(0, irc_channel_is_channel (NULL, "abc"));
    LONGS_EQUAL(0, irc_channel_is_channel (NULL, "/abc"));
    LONGS_EQUAL(0, irc_channel_is_channel (NULL, ":abc"));

    /* valid channel */
    LONGS_EQUAL(1, irc_channel_is_channel (NULL, "#abc"));
    LONGS_EQUAL(1, irc_channel_is_channel (NULL, "##abc"));
    LONGS_EQUAL(1, irc_channel_is_channel (NULL, "&abc"));
    LONGS_EQUAL(1, irc_channel_is_channel (NULL, "&&abc"));

    /* server with chantypes = "#" */
    server = irc_server_alloc ("my_ircd");
    CHECK(server);
    if (server->chantypes)
        free (server->chantypes);
    server->chantypes = strdup ("#");

    /* empty channel */
    LONGS_EQUAL(0, irc_channel_is_channel (server, NULL));
    LONGS_EQUAL(0, irc_channel_is_channel (server, ""));

    /* not a channel */
    LONGS_EQUAL(0, irc_channel_is_channel (server, "abc"));
    LONGS_EQUAL(0, irc_channel_is_channel (server, "/abc"));
    LONGS_EQUAL(0, irc_channel_is_channel (server, ":abc"));
    LONGS_EQUAL(0, irc_channel_is_channel (server, "&abc"));
    LONGS_EQUAL(0, irc_channel_is_channel (server, "+abc"));
    LONGS_EQUAL(0, irc_channel_is_channel (server, "!abc"));

    /* valid channel */
    LONGS_EQUAL(1, irc_channel_is_channel (server, "#abc"));
    LONGS_EQUAL(1, irc_channel_is_channel (server, "##abc"));

    irc_server_free (server);
}
