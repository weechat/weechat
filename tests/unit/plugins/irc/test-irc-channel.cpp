/*
 * SPDX-FileCopyrightText: 2019-2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* Test IRC channel functions */

#include "CppUTest/TestHarness.h"

#include "tests.h"

extern "C"
{
#include <string.h>
#include "src/core/core-arraylist.h"
#include "src/gui/gui-buffer.h"
#include "src/gui/gui-color.h"
#include "src/plugins/irc/irc-channel.h"
#include "src/plugins/irc/irc-nick.h"
#include "src/plugins/irc/irc-server.h"

extern struct t_arraylist *irc_channel_get_list_private (struct t_irc_server *server,
                                                         const char *nickname);
extern void irc_nick_set_prefixes (struct t_irc_server *server,
                                   struct t_irc_nick *nick,
                                   const char *prefixes);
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

    /* Unknown nick or name of a channel. */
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

    /* No server, default chantypes = "#&+!" */

    /* Empty channel */
    LONGS_EQUAL(0, irc_channel_is_channel (NULL, NULL));
    LONGS_EQUAL(0, irc_channel_is_channel (NULL, ""));

    /* Not a channel */
    LONGS_EQUAL(0, irc_channel_is_channel (NULL, "abc"));
    LONGS_EQUAL(0, irc_channel_is_channel (NULL, "/abc"));
    LONGS_EQUAL(0, irc_channel_is_channel (NULL, ":abc"));

    /* Valid channel */
    LONGS_EQUAL(1, irc_channel_is_channel (NULL, "#abc"));
    LONGS_EQUAL(1, irc_channel_is_channel (NULL, "##abc"));
    LONGS_EQUAL(1, irc_channel_is_channel (NULL, "&abc"));
    LONGS_EQUAL(1, irc_channel_is_channel (NULL, "&&abc"));

    /* Server with chantypes = "#" */
    server = irc_server_alloc ("my_ircd");
    CHECK(server);
    if (server->chantypes)
        free (server->chantypes);
    server->chantypes = strdup ("#");

    /* Empty channel */
    LONGS_EQUAL(0, irc_channel_is_channel (server, NULL));
    LONGS_EQUAL(0, irc_channel_is_channel (server, ""));

    /* Not a channel */
    LONGS_EQUAL(0, irc_channel_is_channel (server, "abc"));
    LONGS_EQUAL(0, irc_channel_is_channel (server, "/abc"));
    LONGS_EQUAL(0, irc_channel_is_channel (server, ":abc"));
    LONGS_EQUAL(0, irc_channel_is_channel (server, "&abc"));
    LONGS_EQUAL(0, irc_channel_is_channel (server, "+abc"));
    LONGS_EQUAL(0, irc_channel_is_channel (server, "!abc"));

    /* Valid channel */
    LONGS_EQUAL(1, irc_channel_is_channel (server, "#abc"));
    LONGS_EQUAL(1, irc_channel_is_channel (server, "##abc"));

    irc_server_free (server);
}

/*
 * Test functions:
 *   irc_channel_refresh_self_prefix
 */

TEST(IrcChannel, RefreshSelfPrefix)
{
    struct t_irc_server *server;
    struct t_irc_channel *channel;
    struct t_irc_nick *nick;
    char *prompt;

    irc_channel_refresh_self_prefix (NULL, NULL);

    run_cmd_quiet ("/mute /server add test_prefix fake:127.0.0.1");
    run_cmd_quiet ("/connect test_prefix");

    server = irc_server_search ("test_prefix");
    CHECK(server);
    irc_server_set_nick (server, "alice");

    channel = irc_channel_new (server, IRC_CHANNEL_TYPE_CHANNEL, "#test", 0, 0);
    CHECK(channel);
    CHECK(channel->buffer);

    irc_channel_refresh_self_prefix (server, NULL);
    irc_channel_refresh_self_prefix (NULL, channel);

    nick = irc_nick_new (server, channel, "alice", "user@host", "@", 0, NULL, NULL);
    CHECK(nick);

    /* Prompt is refreshed with our own nick prefix. */
    gui_buffer_set (channel->buffer, "input_prompt", "");
    STRCMP_EQUAL(NULL, channel->buffer->input_prompt);
    irc_channel_refresh_self_prefix (server, channel);
    prompt = gui_color_decode (channel->buffer->input_prompt, NULL);
    STRCMP_EQUAL("@alice", prompt);
    free (prompt);

    /* Prompt is refreshed after our own nick prefix changed. */
    irc_nick_set_prefixes (server, nick, NULL);
    prompt = gui_color_decode (channel->buffer->input_prompt, NULL);
    STRCMP_EQUAL("@alice", prompt);
    free (prompt);
    irc_channel_refresh_self_prefix (server, channel);
    prompt = gui_color_decode (channel->buffer->input_prompt, NULL);
    STRCMP_EQUAL("alice", prompt);
    free (prompt);

    /* Prompt is refreshed when our own nick is removed from channel. */
    irc_nick_set_prefixes (server, nick, "@");
    irc_channel_refresh_self_prefix (server, channel);
    prompt = gui_color_decode (channel->buffer->input_prompt, NULL);
    STRCMP_EQUAL("@alice", prompt);
    free (prompt);
    irc_nick_free (server, channel, nick);
    prompt = gui_color_decode (channel->buffer->input_prompt, NULL);
    STRCMP_EQUAL("alice", prompt);
    free (prompt);

    gui_buffer_close (channel->buffer);

    run_cmd_quiet ("/mute /disconnect test_prefix");
    run_cmd_quiet ("/mute /server del test_prefix");
}
